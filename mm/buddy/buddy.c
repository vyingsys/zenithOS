/* SPDX-License-Identifier: GPL-2.0-only */
#include <zos/mm/buddy.h>
#include <zos/memblock.h>
#include <zos/compile/limits.h>
#include <zos/virt.h>
#include <zos/fb.h>
#include <zos/mm/page.h>
#include <zos/panic.h>
#include <zos/spinlock.h>
#include <zos/string.h>
#include <zos/rng.h>
#include "internal.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define PGFL_CHECK_AT_FREE (PGFL_ALWAYS_FORBIDDEN | PGFL_UNDEFINED | PGFL_FREE | PGFL_SLAB | PGFL_RESERVED)
#define PGFL_CHECK_AT_PREP  (PGFL_ALWAYS_FORBIDDEN | PGFL_UNDEFINED | PGFL_FREE | PGFL_SLAB | PGFL_RESERVED)

/* Locking: one lock per zone, IRQs off. A buddy pair never spans two zones,
 * so one lock covers a whole merge. */
static zone_t zones[ZONE_COUNT];

static const uint64_t zone_limits[ZONE_COUNT] = {
    [ZONE_DMA]    = ZONE_DMA_LIMIT_PFN,
    [ZONE_DMA32]  = ZONE_DMA32_LIMIT_PFN,
    [ZONE_NORMAL] = UINT64_MAX, /* Actual value is where physical RAM ends */
};

static inline zone_types_t pfn_to_zone_id(uint64_t pfn) {
    if(pfn < ZONE_DMA_LIMIT_PFN) return ZONE_DMA;
    if(pfn < ZONE_DMA32_LIMIT_PFN) return ZONE_DMA32;
    return ZONE_NORMAL;
}

static void _link(zone_t* zone, page_t* page, uint8_t order) {
    if(order > MAX_BUDDY_ORDER) panic("buddy: received exagerated order, avoided corruption");
    page_t* old_head = zone->free_area[order].head;
    page->order = order;

    if(old_head != NULL) {
        old_head->buddy.prev = page;
    } 
    page->buddy.next = old_head;

    page->buddy.prev = NULL;
    zone->free_area[order].head = page;
    zone->free_area[order].nr_free++;
}

static void _unlink(zone_t* zone, page_t* page) {
    uint8_t order = page->order;
    if(order > MAX_BUDDY_ORDER) panic("buddy: corruption on unlink - order");

    if(page->buddy.prev != NULL) {
        page_t* prev = page->buddy.prev;
        prev->buddy.next = page->buddy.next;
    } else {
        zone->free_area[order].head = page->buddy.next;
    }

    if(page->buddy.next != NULL) {
        page_t* next = page->buddy.next;
        next->buddy.prev = page->buddy.prev;
    }

    zone->free_area[order].nr_free--;
    page->buddy.next = NULL;
    page->buddy.prev = NULL;
}

static page_t* _split(zone_t* zone, page_t* page) {
    uint8_t order = page->order;
    if(order == 0) panic("buddy: split page order is 0");
    if(order > MAX_BUDDY_ORDER) panic("buddy: split page order is greater than managed max order");
    
    uint8_t new_order = page->order - 1;
    uint64_t pfn_a = page_to_pfn(page);
    uint64_t pfn_b = (pfn_a + (1 << new_order));

    zone_types_t expected_zone_id = (zone_types_t)(zone - zones);
    zone_types_t zone_id = pfn_to_zone_id(pfn_a);
    if(zone_id != expected_zone_id || pfn_to_zone_id(pfn_b) != expected_zone_id)
        panic("buddy: split zone mismatch");
    
    page_t* new_page = pfn_to_page(pfn_b);
    page->order = new_order;
    new_page->order = new_order;
    SetPageFree(new_page);
    _link(zone, new_page, new_order);
    return page;
}

static page_t* _merge(zone_t* zone, page_t* page) {
    uint8_t order = page->order;
    if(order >= MAX_BUDDY_ORDER) return NULL;

    uint64_t pfn = page_to_pfn(page);
    uint64_t buddy_pfn = (pfn ^ (1ULL << order));

    if(buddy_pfn >= get_max_pfn()) {
        /* TAINT */
        printf("\n@f[BUDDY]: MERGE PFN EXCEEDS MAX PFN! (%x vs %x)", buddy_pfn, get_max_pfn());
        return NULL;
    }
    zone_types_t expected_zone_id = (zone_types_t)(zone - zones);
    zone_types_t zone_id = pfn_to_zone_id(pfn);
    if(zone_id != expected_zone_id)
        panic("buddy: merge zone mismatch");
    if(pfn_to_zone_id(buddy_pfn) != expected_zone_id)
        return NULL;

    page_t* buddy = pfn_to_page(buddy_pfn);
    if(!PageFree(buddy)) return NULL;
    if(buddy->order != page->order) return NULL;
    if(buddy->buddy.prev == NULL && zone->free_area[order].head != buddy) return NULL;

    _unlink(zone, buddy);
    page_t* base = (pfn < buddy_pfn) ? page : buddy;
    base->order = order + 1;
    return base;
}

static inline uint8_t _max_block_order(uint64_t pfn, uint64_t end_pfn) {
    uint64_t pages = end_pfn - pfn;
    uint8_t align_order = (pfn == 0) ? MAX_BUDDY_ORDER : (uint8_t)__builtin_ctzll(pfn);
    uint8_t size_order = (uint8_t)(63 - __builtin_clzll(pages));
    uint8_t chosen = (align_order < size_order) ? align_order : size_order;
    if(chosen > MAX_BUDDY_ORDER) chosen = MAX_BUDDY_ORDER;
    return chosen;
}

static inline uint8_t _max_zoned_block_order(uint64_t pfn, uint64_t end_pfn, zone_types_t zone_id) {
    uint64_t zone_end = zone_limits[zone_id];
    uint64_t bound = (zone_end < end_pfn) ? zone_end : end_pfn;
    return _max_block_order(pfn, bound);
}

static void* _buddy_alloc_in_zone(zone_types_t zone_id, uint8_t order) {
    uint64_t rflags = spin_irqsave(&zones[zone_id].lock);
    uint8_t o = order;
    while(zones[zone_id].free_area[o].head == NULL) {
        o++;
        if(o > MAX_BUDDY_ORDER) break;
    }
    if(o > MAX_BUDDY_ORDER || zones[zone_id].free_area[o].head == NULL) {
        spin_irqrestore(&zones[zone_id].lock, rflags);
        return NULL;
    }
    page_t* block = zones[zone_id].free_area[o].head;
    if(!PageFree(block)) panic("buddy: incoherent free list, aborting");
    _unlink(&zones[zone_id], block);
    while(o > order) {
        block = _split(&zones[zone_id], block);
        o--;
    }
    ClearPageFree(block);
    uint64_t base_pfn = page_to_pfn(block);
    uint64_t end_pfn = base_pfn + (1ULL << order);
    for(uint64_t pfn = base_pfn; pfn < end_pfn; pfn++) {
        page_t* page = pfn_to_page(pfn);
        ClearPageFree(page);
        pfn_to_page(pfn)->order = order;
    }
    zones[zone_id].free_pages -= (1ULL << order);
    spin_irqrestore(&zones[zone_id].lock, rflags);
    return (void*)PFN2V(page_to_pfn(block));
}

void* buddy_alloc(uint8_t order, zone_types_t zone) {
    if(order > MAX_BUDDY_ORDER) return NULL;
    if(zone >= ZONE_COUNT) return NULL;
    for(int i = (int)zone; i >= (int)ZONE_DMA; i--) {
        void* result = _buddy_alloc_in_zone((zone_types_t)i, order);
        if(result != NULL) return result;
    }
    return NULL;
}

void* buddy_alloc_strict(uint8_t order, zone_types_t zone) {
    if(order > MAX_BUDDY_ORDER) return NULL;
    if(zone >= ZONE_COUNT) return NULL;
    return _buddy_alloc_in_zone(zone, order);
}

void buddy_free(void* addr, uint8_t order) {
    if(order > MAX_BUDDY_ORDER) panic("buddy: caught order exceeding managed max order");
    if((uintptr_t)addr & (PAGE_SIZE - 1)) panic("buddy: free - unaligned address");
    if(V2PFN(addr) & ((1ULL << order) - 1)) panic("buddy: free - unaligned address for given order");
    uint64_t pfn = V2PFN(addr);
    page_t* page = pfn_to_page(pfn);
    zone_t* zone = &zones[pfn_to_zone_id(pfn)];
    uint64_t rflags = spin_irqsave(&zone->lock);
    if(PageCheck(page, PGFL_CHECK_AT_FREE, 0)) panic("buddy: tail");
    if(page->order != order) panic("buddy: tried to free block with wrong order");
    page_t* current = page;
    page_t* merged;
    uint8_t original_order = order;
    uint64_t base_pfn = page_to_pfn(page);
    uint64_t end_pfn = base_pfn + (1ULL << original_order);
    for(uint64_t mark_pfn = base_pfn; mark_pfn < end_pfn; mark_pfn++) {
        SetPageFree(pfn_to_page(mark_pfn));
    }
    while((merged = _merge(zone, current)) != NULL) {
        current = merged;
    }
    order = current->order;
    _link(zone, current, order);
    zone->free_pages += (1 << original_order);
    spin_irqrestore(&zone->lock, rflags);
}

/* PageAdopt() writes page metadata without the zone lock: the range must not
 * be reachable by the allocator yet (boot, or freshly retired memory). */
void buddy_donate(uint64_t phys_start, uint64_t phys_end) {
    uint64_t start_pfn = PHYS2PFN(phys_start);
    uint64_t end_pfn = PHYS2PFN(phys_end);
    while(start_pfn < end_pfn) {
        zone_types_t zone_id = pfn_to_zone_id(start_pfn);
        uint8_t order = _max_zoned_block_order(start_pfn, end_pfn, zone_id);
        uint64_t block_end_pfn = start_pfn + (1ULL << order);
        for(uint64_t p = start_pfn; p < block_end_pfn; p++) {
            page_t* page = pfn_to_page(p);
            if(page->type != PGTP_RAM) {
                panic("buddy: donated non RAM page");
            }
            PageAdopt(page, order);
        }
        buddy_free((void*)PFN2V(start_pfn), order);
        start_pfn = block_end_pfn;
    }
}

void buddy_adopt(uint64_t phys_start, uint64_t phys_end) {
    uint64_t start_pfn = PHYS2PFN(phys_start);
    uint64_t end_pfn = PHYS2PFN(phys_end);
    while(start_pfn < end_pfn) {
        zone_types_t zone_id = pfn_to_zone_id(start_pfn);
        uint8_t order = _max_zoned_block_order(start_pfn, end_pfn, zone_id);
        uint64_t block_end_pfn = start_pfn + (1ULL << order);
        for(uint64_t p = start_pfn; p < block_end_pfn; p++) {
            page_t* page = pfn_to_page(p);
            if(page->type != PGTP_RAM) {
                printf("\n@a[BUDDY]: Tried to adopt %s%s%s%s%s page(pfn: %x / addr: %x)", (page->type == PGTP_UNDEFINED) ? "UNDEFINED" : "",
                                        (page->type == PGTP_UNDESCRIBED) ? "UNDESCRIBED" : "", (page->type == PGTP_MMIO) ? "MMIO" : "",
                                        (page->type == PGTP_RESERVED) ? "RESERVED" : "", (page->type == PGTP_EFI_RESERVED) ? "EFI RESERVED" : "",
                                        page_to_pfn(page), page_to_pfn(page) * PAGE_SIZE);
                panic("buddy: adopted non RAM page");
            }
            PageAdopt(page, order);
        }
        start_pfn = block_end_pfn;
    }
}

static uint8_t g_bad_page_count = 0;
static void _buddy_seed_cb(uint64_t phys_start, uint64_t size, void* ctx) {
    (void)ctx; /* Reserved for future use */
    if(phys_start & (PAGE_SIZE - 1))  {
        printf("\n@f[Buddy]: alignment fail - phys_start=%x", phys_start);
        panic("buddy: alignment check - callback");
    }
    if(size & (PAGE_SIZE - 1)) {
        printf("\n@f[Buddy]: alignment fail - size=%x (phys_start was %x)", size, phys_start);
        panic("buddy: alignment check - callback");
    }
    uint64_t start_pfn = PHYS2PFN(phys_start);
    uint64_t end_pfn = start_pfn + PHYS2PFN(size);
    uint64_t run_start = start_pfn;
    for(uint64_t p = start_pfn; p < end_pfn; p++) {
        page_t* page = pfn_to_page(p);
        bool bad = false;
        if(PageCheck(page, PGFL_CHECK_AT_PREP, 0)) {
            bad = true;
            printf("\n@w[Buddy]: bad page at %x (%x), setting BAD PAGe(flags: %x) %s%s", p, PFN2PHYS(p), page->flags, (PageReserved(page)) ? "(RESERVED)" : "", (PageUndefined(page)) ? " (UNDEFINED)" : "");
            SetPageBad(page);
            g_bad_page_count++;
            if(g_bad_page_count >= 16) panic("buddy: too many bad pages at init");
        } 
        if(page->type != PGTP_RAM) {
            bad = true;
            printf("\n@w[Buddy]: bad page at %x (%x), setting BAD SET (type: %x) %s%s%s%s%s", p, PFN2PHYS(p), page->type,
                            (page->type == 0) ? "(UNDEFINED)" : "", (page->type == 1) ? "(UNDESCRIBED)" : "",
                            (page->type == 3) ? "(MMIO)" : "", (page->type == 4) ? "(RESERVED)" : "", (page->type == 5) ? "(EFI RESERVED)" : "");
            page->flags = PAGE_BAD_SET;
            g_bad_page_count++;
            if(g_bad_page_count >= 16) panic("buddy: too many bad pages at init");
        }
        if(bad) {
            if(p > run_start) buddy_donate(PFN2PHYS(run_start), PFN2PHYS(p));
            run_start = p + 1;
        }
    }
    if(end_pfn > run_start) buddy_donate(PFN2PHYS(run_start), PFN2PHYS(end_pfn));
}

#ifdef BUDDY_STRESS_TEST
    #define PGFL_AUDIT_MARK (1ULL << 3)
    PAGE_FLAG(Mark, PGFL_AUDIT_MARK)

    void buddy_audit(void) {
        uint64_t grand_total = 0;
        for(zone_types_t zone = ZONE_DMA; zone < ZONE_COUNT; zone++) {
            uint64_t rflags = spin_irqsave(&zones[zone].lock);
            uint64_t total = 0;
            for(uint8_t order = 0; order <= MAX_BUDDY_ORDER; order++) {
                uint64_t count = 0;
                for(page_t* page = zones[zone].free_area[order].head; page != NULL; page = page->buddy.next) {
                    count++;
                    if(count > get_max_pfn()) {
                        panic("buddy/audit: cycle in free list");
                    }
                    uint64_t pfn = page_to_pfn(page);
                    if(pfn >= get_max_pfn()) {
                        printf("\n@f[BUDDY]: Buddy at order %u in zone %u exceeds max pfn (%x vs %x)", order, zone, pfn, get_max_pfn());
                        panic("buddy: audit failure");
                    }
                    if(pfn % (1ULL << order) != 0) {
                        printf("\n@f[BUDDY]: Buddy at order %u in zone %u is not multiple of its order(PFN: %x)", order, zone, pfn);
                        panic("buddy: audit failure");
                    }
                    if(pfn + (1ULL << order) > get_max_pfn()) {
                        printf("\n@f[BUDDY]: Buddy range at order %u in zone %u exceeds max pfn (%x vs %x)", order, zone, pfn, get_max_pfn());
                        panic("buddy: audit failure");
                    }
                    if(page->order != order) {
                        printf("\n@f[BUDDY]: Buddy at order %u in zone %u has different order(has %u vs %u) (PFN: %x)", order, zone, page->order, order, pfn);
                        panic("buddy: audit failure");
                    }
                    if(pfn_to_zone_id(pfn) != zone || pfn_to_zone_id(pfn + (1ULL << order) - 1) != zone) {
                        printf("\n@f[BUDDY]: Buddy at order %u in zone %u contains memory outside of zone(%x -> %x)", order, zone, pfn, pfn + (1ULL << order));
                        panic("buddy: audit failure");
                    }
                    for(uint64_t i = pfn; i < pfn + (1ULL << order); i++) {
                        page_t* tail = pfn_to_page(i);
                        if(!PageFree(tail) || tail->type != PGTP_RAM) {
                            printf("\n@f[BUDDY]: Page %u fails check:", i);
                            printf("\n@f Free: %s", PageFree(tail) ? "YES" : "NO");
                            printf("\n@f Type: %u vs %u", tail->type, PGTP_RAM);
                            panic("buddy: audit failure");
                        }
                        if(PageMark(tail)) {
                            printf("\n@f[BUDDY]: Already marked! Page %u (head: %x) at order %u in zone %u", i, pfn, order, zone);
                            printf("\n@f Pages counted so far: %u - Next: %x / Prev: %x", count, tail->buddy.next, tail->buddy.prev);
                            panic("buddy: audit failure");
                        } else SetPageMark(tail);
                    }
                    if(order < MAX_BUDDY_ORDER) {
                        uint64_t buddy_pfn = (pfn ^ (1ULL << order));
                        if(buddy_pfn < get_max_pfn()) {
                            page_t* buddy = pfn_to_page(buddy_pfn);
                            if(PageFree(buddy) && buddy_pfn > pfn && buddy->order == order) {
                                printf("\n@f[BUDDY]: Merge did not happen in zone %u at order %u (%x -> %x)", zone, order, pfn, buddy_pfn);
                                panic("buddy: audit failure");
                            } 
                        }
                        
                    }
                }
                if(count != zones[zone].free_area[order].nr_free) {
                    printf("\n@f[BUDDY]: Reported free buddys at order %u in zone %u is incoherent (%x vs %x)", order, zone, count, zones[zone].free_area[order].nr_free);
                    panic("buddy: audit failure");
                }
                total += count << order;
            }
            if(total != zones[zone].free_pages) {
                printf("\n@f[BUDDY]: Reported free pages in zone %u is incoherent (%x vs %x)", zone, total, zones[zone].free_pages);
                panic("buddy: audit failure");
            }
            grand_total += total;
            spin_irqrestore(&zones[zone].lock, rflags);
        }
        uint64_t free = 0;
        for(uint64_t i = 0; i < get_max_pfn(); i++) {
            page_t* page = pfn_to_page(i);
            ClearPageMark(page);
            if(PageFree(page)) {
                if(!(PageBad(page) || PageReserved(page) || PageUndefined(page) || PageSlab(page) || page->type != PGTP_RAM)) {
                    free++;
                }
            }
        }
        if(grand_total != free) {
            printf("\n@f[BUDDY]: free pages in lists %x vs metadata %x", grand_total, free);
            uint32_t shown = 0;
            for(uint64_t i = 0; i < get_max_pfn() && shown < 8; i++) {
                page_t* p = pfn_to_page(i);
                if(PageFree(p) && !(PageBad(p) || PageReserved(p) || PageUndefined(p) || PageSlab(p) || p->type != PGTP_RAM)) {
                    printf("\n  stray: pfn %x flags %x type %u order %u", i, p->flags, p->type, p->order);
                    shown++;
                }
            }
            panic("buddy: audit failure");
        }
    }

    typedef struct {
        uint64_t free_pages[ZONE_COUNT];
        uint64_t nr_free[ZONE_COUNT][MAX_BUDDY_ORDER + 1];
    } buddy_snapshot_t;

    static buddy_snapshot_t snap_a;
    static buddy_snapshot_t snap_b;

    void buddy_snapshot_take(buddy_snapshot_t *s) {
        for(zone_types_t zone = 0; zone < ZONE_COUNT; zone++) {
            uint64_t rflags = spin_irqsave(&zones[zone].lock);
            s->free_pages[zone] = zones[zone].free_pages;
            for(uint8_t order = 0; order <= MAX_BUDDY_ORDER; order++) {
                s->nr_free[zone][order] = zones[zone].free_area[order].nr_free;
            }
            spin_irqrestore(&zones[zone].lock, rflags);
        }
    }

    bool buddy_snapshot_equal(const buddy_snapshot_t *a, const buddy_snapshot_t *b) {
        for(zone_types_t zone = 0; zone < ZONE_COUNT; zone++) {
            if(a->free_pages[zone] != b->free_pages[zone]) {
                printf("\n@f[BUDDY]: Snapshot failed in zone %u (%x vs %x)", zone, a->free_pages[zone], b->free_pages[zone]);
                return false;
            }
            for(uint8_t order = 0; order <= MAX_BUDDY_ORDER; order++) {
                if(a->nr_free[zone][order] != b->nr_free[zone][order]) {
                    printf("\n@f[BUDDY]: Snapshot failed in zone %u at order %u (%x vs %x)", zone, order, a->nr_free[zone][order], b->nr_free[zone][order]);
                    return false;
                }
            }
        }
        return true;
    }

    // void buddy_stress_test(void) {
    //     buddy_snapshot_take(&snap_a);
    //     void* prev = NULL;
    //     void* addr = buddy_alloc_strict(0, ZONE_NORMAL);
    //     uint64_t count = 0;
    //     while(addr) {
    //         if(V2PFN(addr) < ZONE_DMA32_LIMIT_PFN || V2PFN(addr) >= get_max_pfn()) {
    //             printf("\n@f[BUDDY]: Strict alloc exceeds limits");
    //             panic("buddy: audit failure");
    //         }
    //         count++;
    //         *(void**)addr = prev;
    //         prev = addr;
    //         addr = buddy_alloc_strict(0, ZONE_NORMAL);
    //     }
    //     if(zones[ZONE_NORMAL].free_pages != 0) {
    //         printf("\n@f[BUDDY]: ZONE_NORMAL reports free memory even after allegedly using it all");
    //         panic("buddy: audit failure");
    //     }
    //     if(count != snap_a.free_pages[ZONE_NORMAL]) {
    //         printf("\n@f[BUDDY]: Allocation count differs from free pages (%x vs %x)", count, snap_a.free_pages[ZONE_NORMAL]);
    //         panic("buddy: audit failure");
    //     }
    //     printf("\n[BUDDY]: Audit #1");
    //     buddy_audit();
    //     while(prev) {
    //         void* next = *(void**)prev;
    //         buddy_free(prev, 0);
    //         prev = next;
    //     }
    //     printf("\n[BUDDY]: Audit #2");
    //     buddy_audit();
    //     buddy_snapshot_take(&snap_b);
    //     if(!buddy_snapshot_equal(&snap_a, &snap_b)) {
    //         printf("\n@f[BUDDY]: Snapshots are not equal");
    //         panic("buddy: audit failure");
    //     }
    // }

    static inline uint64_t mix(uint64_t x) {
        uint64_t z = x;
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        z ^= (z >> 31);
        return z;
    }

    static void fill_pattern(void* block, uint8_t order, uint64_t tag) {
        uint64_t size = (uint64_t)PAGE_SIZE << order;
        *(uint64_t*)block = tag;
        *(uint64_t*)((uint8_t*)block + 8) = (uint64_t)order;
        uint64_t n = (size - 16) / 8;
        uint64_t h = mix((uint64_t)block ^ mix(tag));
        uint64_t* words = (uint64_t*)((uint8_t*)block + 16);
        for(uint64_t i = 0; i < n; i++) {
            uint64_t pattern = mix(h + i * 0x9E3779B97F4A7C15);
            pattern = mix(pattern);
            words[i] = pattern;
        }
    }

    static bool verify_pattern(void* block, uint8_t order, uint64_t tag) {
        uint64_t rtag = *(uint64_t*)block;
        uint64_t rorder = *(uint64_t*)((uint8_t*)block + 8);
        if(rtag != tag || rorder != order) {
            printf("\n@f[BUDDY]: Header mismatch on verify (%x vs %x - %x vs %x)", rtag, tag, rorder, order);
            return false;
        }
        uint64_t size = (uint64_t)PAGE_SIZE << order;
        uint64_t n = (size - 16) / 8;
        uint64_t h = mix((uint64_t)block ^ mix(tag));
        uint64_t* words = (uint64_t*)((uint8_t*)block + 16);
        for(uint64_t i = 0; i < n; i++) {
            uint64_t pattern = mix(h + i * 0x9E3779B97F4A7C15);
            pattern = mix(pattern);
            if(words[i] != pattern) {
                printf("\n@f[BUDDY]: Pattern mismatch on verify - Index %u of block %x / Expected: %x / Found: %x", i, block, pattern, words[i]);
                return false;
            }
        }
        return true;
    }

    void buddy_stress_test(void) {
        buddy_snapshot_t snap_c;
        buddy_snapshot_t snap_d;
        buddy_snapshot_take(&snap_c);
        for(uint8_t order = 0; order <= MAX_BUDDY_ORDER; order++) {
            printf("\n[BUDDY]: Auditing order %u...", order);
            buddy_snapshot_take(&snap_a);
            uint64_t snap_free_a = 0;
            void* prev = NULL;
            void* addr = buddy_alloc(order, ZONE_NORMAL);
            uint64_t count = 0;
            while(addr) {
                count++;
                *(void**)addr = prev;
                prev = addr;
                addr = buddy_alloc(order, ZONE_NORMAL);
            }
            buddy_snapshot_t snap_full;
            buddy_snapshot_take(&snap_full);
            uint64_t snap_free = 0;
            for(zone_types_t z = 0; z < ZONE_COUNT; z++) {
                snap_free += snap_full.free_pages[z];
                snap_free_a += snap_a.free_pages[z];
                for(uint8_t o = order; o <= MAX_BUDDY_ORDER; o++) {
                    if(snap_full.nr_free[z][o] != 0) {
                        printf("\n@f[BUDDY]: Split did not work");
                        panic("buddy: audit failure");
                    }
                }
            }
            printf("\n[BUDDY]: Audit #1");
            buddy_audit();
            void* node = prev; void* keep = NULL;
            uint64_t free_count = 0;
            while(node) {
                void* next = *(void**)node;
                if(((V2PFN(node) >> order) & 1) == 0) {
                    buddy_free(node, order);
                    free_count++;
                }
                else { *(void**)node = keep; keep = node; }
                node = next;
            }
            if(((count << order) + snap_free) != snap_free_a) {
                printf("\n@f[BUDDY]: Mismatch (%x vs %x)", ((count << order) + snap_free), snap_free_a);
                panic("buddy: audit failure");
            }
            buddy_snapshot_t snap_half;
            buddy_snapshot_take(&snap_half);
            uint64_t snap_count = 0;
            for(zone_types_t z = 0; z < ZONE_COUNT; z++) {
                snap_count += snap_half.nr_free[z][order];
                for(uint8_t o = 0; o <= MAX_BUDDY_ORDER; o++) {
                    if(o == order) continue;
                    if(snap_half.nr_free[z][o] != snap_full.nr_free[z][o]) {
                        printf("\n@f[BUDDY]: Unexpected change at order %u in zone %u after half free(%x -> %x) - test order %u",
                            o, z, snap_full.nr_free[z][o], snap_half.nr_free[z][o], order);
                        panic("buddy: audit failure");
                    }
                }
            }
            if(free_count != snap_count) {
                printf("\n@f[BUDDY]: Free count and snap count are not equal (%x vs %x) - order %u", free_count, snap_count, order);
                panic("buddy: audit failure");
            }
            if(order != MAX_BUDDY_ORDER) {
                if(buddy_alloc(order + 1, ZONE_NORMAL) != NULL) {
                    printf("\n@f[BUDDY]: Buddy allocated even after alleged full");
                    panic("buddy: audit failure");
                }
            }
            printf("\n[BUDDY]: Audit #2");
            buddy_audit();
            while(keep) {
                void* next = *(void**)keep;
                buddy_free(keep, order);
                keep = next;
            }
            buddy_snapshot_take(&snap_b);
            if(!buddy_snapshot_equal(&snap_a, &snap_b)) {
                printf("\n@f[BUDDY]: Snapshot not equal");
                panic("buddy: stress test failure");
            }
        }
        buddy_snapshot_take(&snap_d);
        if(!buddy_snapshot_equal(&snap_c, &snap_d)) {
            printf("\n@f[BUDDY]: Snapshot not equal");
            panic("buddy: stress test failure");
        }
    }
#endif

static bool initialised = false;
void setup_buddy(void) {
    if(initialised == true) panic("buddy: called setup a second time");
    memset(zones, 0, sizeof(zones));
    for(int i = 0; i < ZONE_COUNT; i++) spin_init(&zones[i].lock);
    memblock_free_all(_buddy_seed_cb, NULL);
    initialised = true;
    #ifdef BUDDY_STRESS_TEST
        buddy_free(block, 0);
        buddy_audit();
        buddy_stress_test();
    #endif
}

uint64_t buddy_available_pages(void) {
    uint64_t pages = 0;
    for(int i = 0; i < ZONE_COUNT; i++) {
        uint64_t rflags = spin_irqsave(&zones[i].lock);
        pages += zones[i].free_pages;
        spin_irqrestore(&zones[i].lock, rflags);
    }
    return pages;
}
