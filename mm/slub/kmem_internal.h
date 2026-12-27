/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __MM_KMEM_INTERNAL_H
#define __MM_KMEM_INTERNAL_H

#include <stdint.h>
#include <zos/spinlock_types.h>
#include <zos/compile/limits.h>
#include <zos/mm/slub.h>
#include <zos/mm/page.h>
#include <zos/panic.h>
#include <stddef.h>

#define SLUB_CANARY_ALLOC 0x5E6AF4D79B1CE1F2ULL
#define SLUB_CANARY_FREE 0x24FA23F12FCE537BULL

struct page;
typedef struct kmem_cache {
    char name[32];

    uint32_t obj_size;
    uint32_t obj_stride;
    uint16_t objs_per_slab;
    uint16_t align;
    uint32_t canary_offset;
    uint32_t freeptr_offset;
    uint64_t flags;

    spinlock_t lock;
    struct page* partial;
    struct page* full;
    struct page* free;
    uint32_t free_count;

    /* Slot i is written only by CPU i (under lock), except by destroy. */
    struct page* cpu_slab[];
} kmem_cache_t;

#define SLUB_POISON_BYTE 0x6B
#define SLUB_FREE_POOL_CAP 2
#define SLUB_FREELIST_END ((void*)(-1))
#define SLUB_OFFSET_END 0xFFFF

static inline slub_state_t slub_state_load(page_t *page) {
    slub_state_t s;
    s.raw = __atomic_load_n(&page->slub.state.raw, __ATOMIC_ACQUIRE);
    return s;
}

static inline void slub_state_store(page_t *page, slub_state_t s) {
    __atomic_store_n(&page->slub.state.raw, s.raw, __ATOMIC_RELEASE);
}

static inline void slub_list_push(page_t **head, page_t *page) {
    page->slub.prev = NULL;
    page->slub.next = *head;
    if(*head != NULL) {
        (*head)->slub.prev = page;
    }
    *head = page;
}

static inline page_t *slub_list_pop(page_t **head) {
    page_t *page = *head;
    if(page == NULL) {
        return NULL;
    }
    *head = page->slub.next;
    if(*head != NULL) {
        (*head)->slub.prev = NULL;
    }
    page->slub.next = NULL;
    page->slub.prev = NULL;
    return page;
}

static inline void slub_list_remove(page_t **head, page_t *page) {
    if(page->slub.prev != NULL) {
        page->slub.prev->slub.next = page->slub.next;
    } else {
        *head = page->slub.next;
    }
    if(page->slub.next != NULL) {
        page->slub.next->slub.prev = page->slub.prev;
    }
    page->slub.next = NULL;
    page->slub.prev = NULL;
}

static inline void slub_check_free_obj(kmem_cache_t *cache, void *obj) {
    if(cache->flags & SLAB_POISON) {
        uint8_t *bytes = (uint8_t *)obj;
        for(uint32_t i = 0; i < cache->obj_size; i++) {
            if(bytes[i] != SLUB_POISON_BYTE) {
                panic("slub: use-after-free detected");
            }
        }
    }
    if((*(uint64_t *)(obj + cache->canary_offset)) != SLUB_CANARY_FREE) {
        panic("slub: bad canary in $slub_check_free_obj");
    }
}

uint16_t slub_cache_id(kmem_cache_t* cache);
kmem_cache_t* slub_cache_by_id(uint16_t id);
int slub_pool_init(void);
void slub_pool_release(void);
page_t *slub_slab_create(kmem_cache_t *cache);
void slub_slab_destroy(kmem_cache_t *cache, page_t *page);
page_t *slub_ptr_to_page(void *ptr);
#ifdef SLUB_STRESS_TEST
    void slub_audit(kmem_cache_t* cache);
    void kmalloc_audit(void);
#endif

#endif