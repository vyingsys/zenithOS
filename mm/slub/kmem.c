/* SPDX-License-Identifier: GPL-2.0-only */
#include "kmem_internal.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <zos/compile/limits.h>
#include <zos/fb.h>
#include <zos/mm/buddy.h>
#include <zos/mm/page.h>
#include <zos/mm/slub.h>
#include <zos/panic.h>
#include <zos/spinlock.h>
#include <zos/string.h>
#include <zos/sys/error.h>
#include <zos/virt.h>
#include <zos/x64/percpu.h>

#define CACHE_POOL_ORDER 1
#define CACHE_POOL_MAX_AMOUNT (((uint64_t)PAGE_SIZE << CACHE_POOL_ORDER) / sizeof(kmem_cache_t))
_Static_assert(CACHE_POOL_MAX_AMOUNT >= 16, "CACHE_POOL_MAX_AMOUNT less than 16");
#define CACHE_MAP_WORDS (U16_ALIGN_UP(CACHE_POOL_MAX_AMOUNT, 32) / 32)

#define SLUB_POISON_BYTE 0x6B
#define SLUB_BUDDY_ORDER 0x0

static inline slub_state_t slub_state_load(page_t *page) {
    slub_state_t s;
    s.raw = __atomic_load_n(&page->slub.state.raw, __ATOMIC_ACQUIRE);
    return s;
}

static inline void slub_state_store(page_t *page, slub_state_t s) {
    __atomic_store_n(&page->slub.state.raw, s.raw, __ATOMIC_RELEASE);
}

static kmem_cache_t *cache_pool = NULL;
static spinlock_t cache_pool_lock;
static uint32_t cache_map[CACHE_MAP_WORDS];

static int16_t first_free_cache(void) {
    for (uint32_t j = 0; j < CACHE_MAP_WORDS; j++) {
        if (cache_map[j] == 0xFFFFFFFF) {
            continue;
        }
        for (uint32_t k = 0; k < 32; k++) {
            if (!(cache_map[j] & (1ULL << k))) {
                uint32_t slot = j * 32 + k;
                if (slot >= CACHE_POOL_MAX_AMOUNT) {
                    return -1;
                }
                return (int16_t)slot;
            }
        }
    }
    return -1;
}

static void slub_page_push(page_t *page, void *page_virt, void *ptr, uint16_t freeptr_offset,
                           bool *out_was_full, bool *out_became_empty, bool *out_was_frozen) {
    slub_state_t old, new;
    old = slub_state_load(page);
    do {
        new = old;
        void *old_head = (old.freelist == SLUB_OFFSET_END)
                             ? SLUB_FREELIST_END
                             : (void *)((uint8_t *)page_virt + old.freelist);
        *(void **)((uint8_t *)ptr + freeptr_offset) = old_head;
        new.freelist = (uint16_t)((uintptr_t)ptr - (uintptr_t)page_virt);
        new.inuse--;
        new.gen++;
    } while (!__atomic_compare_exchange_n(&page->slub.state.raw, &old.raw, new.raw, false,
                                          __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE));
    *out_was_full = (old.freelist == SLUB_OFFSET_END);
    *out_was_frozen = (old.frozen == 1);
    *out_became_empty = (new.inuse == 0);
}

static void slub_freeze(page_t *page) {
    slub_state_t old, new;
    old = slub_state_load(page);
    do {
        new = old;
        new.frozen = 1;
        new.gen++;
    } while (!__atomic_compare_exchange_n(&page->slub.state.raw, &old.raw, new.raw, false,
                                          __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE));
}

static void *slub_page_pop(kmem_cache_t *cache, page_t *page, void *page_virt) {
    slub_state_t old, new;
    old = slub_state_load(page);
    void *obj = NULL;
    do {
        new = old;
        if (old.freelist == SLUB_OFFSET_END) {
            return NULL;
        }
        obj = (void *)((uint8_t *)page_virt + old.freelist);
        void *next = *(void **)((uint8_t *)obj + cache->freeptr_offset);
        if (next != SLUB_FREELIST_END) {
            uintptr_t off = (uintptr_t)next - (uintptr_t)page_virt;
            if (off >= cache->objs_per_slab * cache->obj_stride || off % cache->obj_stride != 0)
                panic("slub: corrupted freelist");
        }
        new.freelist = (next == SLUB_FREELIST_END)
                           ? SLUB_OFFSET_END
                           : (uint16_t)((uintptr_t)next - (uintptr_t)page_virt);
        new.inuse++;
        new.gen++;
    } while (!__atomic_compare_exchange_n(&page->slub.state.raw, &old.raw, new.raw, false,
                                          __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE));
    return obj;
}

static bool slub_try_unfreeze_full(page_t *page) {
    slub_state_t old, new;
    old = slub_state_load(page);
    do {
        new = old;
        if (old.freelist != SLUB_OFFSET_END)
            return false;
        new.frozen = 0;
        new.gen++;
    } while (!__atomic_compare_exchange_n(&page->slub.state.raw, &old.raw, new.raw, false,
                                          __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE));
    return true;
}

static void slub_free_slot(kmem_cache_t *cache) {
    uint16_t slot = cache - cache_pool;
    uint64_t rflags_cache = spin_irqsave(&cache_pool_lock);
    cache_map[slot / 32] &= ~(1U << (slot % 32));
    spin_irqrestore(&cache_pool_lock, rflags_cache);
}

kmem_cache_t *kmem_cache_create(const char *name, size_t size, uint16_t align, uint64_t flags) {
    if (size == 0 || size > 2048) return NULL;
    if (align == 0) {
        align = sizeof(void *);
    } else if ((align & (align - 1)) != 0) return NULL;
    if (name == NULL) return NULL;
    uint32_t usable = (size > sizeof(void *)) ? size : sizeof(void *);
    usable = U32_ALIGN_UP(usable, sizeof(uint64_t));
    uint32_t raw = (usable + sizeof(uint64_t)) + ((flags & SLAB_POISON) ? sizeof(uint64_t) : 0);
    uint32_t stride = U32_ALIGN_UP(raw, align);
    uint16_t objs_per_slab = PAGE_SIZE / stride;
    if (objs_per_slab == 0) return NULL;
    uint64_t rflags = spin_irqsave(&cache_pool_lock);
    int16_t slot = first_free_cache();
    if (slot < 0) {
        spin_irqrestore(&cache_pool_lock, rflags);
        return NULL;
    }
    cache_map[slot / 32] |= (1U << (slot % 32));
    spin_irqrestore(&cache_pool_lock, rflags);
    kmem_cache_t *cache = &cache_pool[slot];
    memset((void *)cache, 0, sizeof(kmem_cache_t));
    spin_init(&cache->lock);
    strncpy(cache->name, name, 31);
    cache->name[31] = '\0';
    cache->obj_size = size;
    cache->canary_offset = usable;
    cache->freeptr_offset = (flags & SLAB_POISON) ? cache->canary_offset + sizeof(uint64_t) : 0;
    cache->obj_stride = stride;
    cache->align = align;
    cache->objs_per_slab = objs_per_slab;
    cache->flags = flags;
    return cache;
}

static page_t *slab_create(kmem_cache_t *cache) {
    if (cache == NULL) return NULL;
    void *virt = buddy_alloc(SLUB_BUDDY_ORDER, ZONE_NORMAL);
    if (virt == NULL) return NULL;
    page_t *page = pfn_to_page(V2PFN(virt));
    page->slub.next = page->slub.prev = NULL;
    for (uint64_t i = 0; i < cache->objs_per_slab; i++) {
        void *obj = virt + (i * cache->obj_stride);
        *(uint64_t *)(obj + cache->canary_offset) = SLUB_CANARY_FREE;
        if (i + 1 == cache->objs_per_slab) {
            *(void **)(obj + cache->freeptr_offset) = SLUB_FREELIST_END;
        } else {
            *(void **)(obj + cache->freeptr_offset) = virt + (i + 1) * cache->obj_stride;
        }
        if (cache->flags & SLAB_POISON) {
            memset(obj, SLUB_POISON_BYTE, cache->obj_size);
        }
    }
    slub_state_t st;
    st.raw = 0;
    st.cache_id = (uint16_t)(cache - cache_pool);
    slub_state_store(page, st);
    SetPageSlab(page);
    return page;
}

static inline void slub_list_push(page_t **head, page_t *page) {
    page->slub.prev = NULL;
    page->slub.next = *head;
    if (*head != NULL) {
        (*head)->slub.prev = page;
    }
    *head = page;
}

static inline page_t *slub_list_pop(page_t **head) {
    page_t *page = *head;
    if (page == NULL) {
        return NULL;
    }
    *head = page->slub.next;
    if (*head != NULL) {
        (*head)->slub.prev = NULL;
    }
    page->slub.next = NULL;
    page->slub.prev = NULL;
    return page;
}

static inline void slub_list_remove(page_t **head, page_t *page) {
    if (page->slub.prev != NULL) {
        page->slub.prev->slub.next = page->slub.next;
    } else {
        *head = page->slub.next;
    }
    if (page->slub.next != NULL) {
        page->slub.next->slub.prev = page->slub.prev;
    }
    page->slub.next = NULL;
    page->slub.prev = NULL;
}

static void slub_check_free_obj(kmem_cache_t *cache, void *obj) {
    if (cache->flags & SLAB_POISON) {
        uint8_t *bytes = (uint8_t *)obj;
        for (uint32_t i = 0; i < cache->obj_size; i++) {
            if (bytes[i] != SLUB_POISON_BYTE) {
                panic("slub: use-after-free detected");
            }
        }
    }
    if ((*(uint64_t *)(obj + cache->canary_offset)) != SLUB_CANARY_FREE) {
        panic("slub: bad canary in $slub_check_free_obj");
    }
}

static void slub_prepare_obj(kmem_cache_t *cache, void *obj) {
    slub_check_free_obj(cache, obj);
    *(uint64_t *)(obj + cache->canary_offset) = SLUB_CANARY_ALLOC;
}

static void slub_release_obj(kmem_cache_t *cache, void *obj) {
    uint64_t *canary = (uint64_t *)((uint8_t *)obj + cache->canary_offset);
    uint64_t old_canary = __atomic_exchange_n(canary, SLUB_CANARY_FREE, __ATOMIC_ACQ_REL);
    if (old_canary == SLUB_CANARY_FREE) panic("slub: double free detected");
    if (old_canary != SLUB_CANARY_ALLOC) panic("slub: bad canary on free");
    if (cache->flags & SLAB_POISON) {
        memset(obj, SLUB_POISON_BYTE, cache->obj_size);
    }
}

static void slab_destroy(kmem_cache_t *cache, page_t *page) {
    if (slub_state_load(page).inuse != 0) panic("slub: called destroy on used slab");
    void *page_virt = PFN2V(page_to_pfn(page));
    for (uint32_t i = 0; i < cache->objs_per_slab; i++) {
        void *obj = page_virt + (i * cache->obj_stride);
        slub_check_free_obj(cache, obj);
    }
    ClearPageSlab(page);
    slub_state_t zero;
    zero.raw = 0;
    slub_state_store(page, zero);
    buddy_free(page_virt, SLUB_BUDDY_ORDER);
}

/* The caller guarantees nobody uses the cache concurrently: this walks and
 * clears every CPU's cpu_slab[] while their fast paths run without the lock. */
bool kmem_cache_destroy(kmem_cache_t *cache) {
    if (cache == NULL)
        return false;
    uint64_t rflags = spin_irqsave(&cache->lock);
    if (cache->full != NULL || cache->partial != NULL)
        goto fail;
    for (uint16_t i = 0; i < MAX_SUPPORTED_CPUS; i++) {
        if (cache->cpu_slab[i] != NULL && slub_state_load(cache->cpu_slab[i]).inuse != 0)
            goto fail;
    }

    for (uint16_t i = 0; i < MAX_SUPPORTED_CPUS; i++) {
        if (cache->cpu_slab[i] != NULL) {
            slab_destroy(cache, cache->cpu_slab[i]);
            cache->cpu_slab[i] = NULL;
        }
    }

    while (cache->free != NULL) {
        page_t *page = slub_list_pop(&cache->free);
        slab_destroy(cache, page);
    }
    cache->free_count = 0;

    spin_irqrestore(&cache->lock, rflags);
    slub_free_slot(cache);
    return true;

fail:
    spin_irqrestore(&cache->lock, rflags);
    return false;
}

/* Fast path: lockless, IRQs off. INVARIANT: a slab is popped
 * only by the CPU that froze it; frozen slabs are in no list and remote
 * frees only CAS-push into them. Freeze/unfreeze and list moves happen
 * under cache->lock. */
void *kmem_cache_alloc(kmem_cache_t *cache) {
    if (cache == NULL)
        return NULL;
    uint64_t rflags_ext = irqsave();
    uint32_t cpu_id = get_percpu()->cpu_id;
    page_t *slab = cache->cpu_slab[cpu_id];

    if (slab == NULL) {
        goto slow;
    }

    {
        void *page_virt = PFN2V(page_to_pfn(slab));
        void *obj = slub_page_pop(cache, slab, page_virt);

        if (obj == NULL) {
            goto slow;
        }

        slub_prepare_obj(cache, obj);

        irqrestore(rflags_ext);
        return obj;
    }

slow:
    {
        uint64_t rflags_slow = spin_irqsave(&cache->lock);
        void *obj = NULL;

        for (;;) {
            if (slab != NULL) {
                void *page_virt = PFN2V(page_to_pfn(slab));
                obj = slub_page_pop(cache, slab, page_virt);
                if (obj != NULL) {
                    break;
                }
                if (!slub_try_unfreeze_full(slab)) {
                    continue;
                }
                cache->cpu_slab[cpu_id] = NULL;
                slub_list_push(&cache->full, slab);
                slab = NULL;
                continue;
            }

            if (cache->partial != NULL) {
                slab = slub_list_pop(&cache->partial);
            } else if (cache->free != NULL) {
                slab = slub_list_pop(&cache->free);
                cache->free_count--;
            } else {
                slab = slab_create(cache);
                if (slab == NULL) {
                    spin_irqrestore(&cache->lock, rflags_slow);
                    irqrestore(rflags_ext);
                    return NULL;
                }
            }
            slub_freeze(slab);
            cache->cpu_slab[cpu_id] = slab;
        }

        slub_prepare_obj(cache, obj);

        spin_irqrestore(&cache->lock, rflags_slow);
        irqrestore(rflags_ext);
        return obj;
    }
}

static page_t *slub_ptr_to_page(void *ptr) {
    uint64_t pfn = V2PFN(ptr);
    if (pfn >= get_max_pfn()) panic("slub: free of ptr beyond max pfn");
    page_t *page = pfn_to_page(pfn);
    if (!PageSlab(page)) panic("slub: page has no slab flag");
    return page;
}

void kmem_cache_free(kmem_cache_t *cache, void *ptr) {
    if (cache == NULL || ptr == NULL) return;
    page_t *page = slub_ptr_to_page(ptr);
    if (&cache_pool[slub_state_load(page).cache_id] != cache) panic("slub: free on mismatched caches");
    uintptr_t page_base = (uintptr_t)PFN2V(page_to_pfn(page));
    uintptr_t off = (uintptr_t)ptr - page_base;
    if (off % cache->obj_stride != 0 || off >= (uint64_t)cache->objs_per_slab * cache->obj_stride) {
        panic("slub: unaligned free");
    }
    slub_release_obj(cache, ptr);
    uint64_t rflags = spin_irqsave(&cache->lock);
    bool was_full = false, became_empty = false, was_frozen = false;
    slub_page_push(page, (void *)page_base, ptr, cache->freeptr_offset, &was_full, &became_empty,
                   &was_frozen);
    if (!was_frozen) {
        if (was_full) {
            slub_list_remove(&cache->full, page);
            slub_list_push(&cache->partial, page);
        }
        if (became_empty) {
            slub_list_remove(&cache->partial, page);
            if (cache->free_count < SLUB_FREE_POOL_CAP) {
                slub_list_push(&cache->free, page);
                cache->free_count++;
            } else {
                slab_destroy(cache, page);
            }
        }
    }
    spin_irqrestore(&cache->lock, rflags);
}

uint16_t kmem_cache_objs_per_slab(kmem_cache_t *cache) {
    if (cache == NULL) return 0;
    return cache->objs_per_slab;
}

#define KMALLOC_CACHE_COUNT 9
static const size_t kmalloc_sizes[KMALLOC_CACHE_COUNT] = {8, 16, 32, 64, 128, 256, 512, 1024, 2048};
static kmem_cache_t *kmalloc_caches[KMALLOC_CACHE_COUNT];
static const char *const kmalloc_names[KMALLOC_CACHE_COUNT] = {
    "kmalloc-8",   "kmalloc-16",  "kmalloc-32",   "kmalloc-64",   "kmalloc-128",
    "kmalloc-256", "kmalloc-512", "kmalloc-1024", "kmalloc-2048"
};

static bool initialised = false;
int slub_init_global(void) {
    if (initialised == true) return -EEXIST;
    void *pool = buddy_alloc(CACHE_POOL_ORDER, ZONE_NORMAL);
    if (pool == NULL) return -ENOMEM;
    cache_pool = pool;
    spin_init(&cache_pool_lock);
    for (int i = 0; i < KMALLOC_CACHE_COUNT; i++) {
        kmalloc_caches[i] = kmem_cache_create(kmalloc_names[i], kmalloc_sizes[i], 16, 0);
        if (kmalloc_caches[i] == NULL) {
            for (int q = 0; q < i; q++) {
                kmem_cache_destroy(kmalloc_caches[q]);
                kmalloc_caches[q] = NULL;
            }
            buddy_free(pool, CACHE_POOL_ORDER);
            cache_pool = NULL;
            return -ENOMEM;
        }
    }
    printf("\n@s[SLUB]: Initialised");
    initialised = true;
    return 0;
}

void *kmalloc(size_t size) {
    if (size == 0 || size > 2048)
        return NULL;
    for (int i = 0; i < KMALLOC_CACHE_COUNT; i++) {
        if (kmalloc_sizes[i] >= size) {
            return kmem_cache_alloc(kmalloc_caches[i]);
        }
    }
    return NULL;
}

void kfree(void *ptr) {
    if (ptr == NULL) return;
    page_t *page = slub_ptr_to_page(ptr);
    kmem_cache_free(&cache_pool[slub_state_load(page).cache_id], ptr);
}
