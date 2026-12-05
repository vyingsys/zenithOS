/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef GLOBAL_PAGE_STRUCT_H
#define GLOBAL_PAGE_STRUCT_H

#include <stdint.h>
#include <stdbool.h>
#include <zos/compile/limits.h>
#include <zos/bootInfo.h>
#include <zos/mm/slub.h>
#include <zos/virt.h>

#define PGFL_UNDEFINED (1ULL << 0)
#define PGFL_FREE (1ULL << 1)
#define PGFL_SLAB (1ULL << 2)
#define PGFL_BAD_PAGE (1ULL << 62)
#define PGFL_RESERVED (1ULL << 63)

#define PGFL_ALWAYS_FORBIDDEN (PGFL_BAD_PAGE)
#define PAGE_BUDDY_ADOPT_MASK  (~(PGFL_ALWAYS_FORBIDDEN | PGFL_UNDEFINED | PGFL_FREE | PGFL_SLAB | PGFL_RESERVED))

#define PAGE_BAD_SET (PGFL_BAD_PAGE | PGFL_RESERVED)
/* Flags specific for ranges of memory not described in EFI's Memory Map */
#define PAGE_UNDESCRIBED_SET (PGFL_RESERVED | PGFL_UNDEFINED)

typedef enum __attribute__((packed)) {
    PGTP_UNDEFINED = 0,
    PGTP_UNDESCRIBED,
    PGTP_RAM,
    PGTP_MMIO,
    PGTP_RESERVED,
    PGTP_EFI_RESERVED,
} page_type_t;

typedef struct page {
    uint64_t flags;
    page_type_t type;
    uint8_t order;
    union {
        struct {
            struct page* next;
            struct page* prev;
        } buddy;
        struct {
            struct page* next;
            struct page* prev;
            slub_state_t state;            
        } slub;
    };
} page_t;

#define PAGE_FLAG(uname, bit) \
static inline bool Page##uname(page_t* page) { return (__atomic_load_n(&page->flags, __ATOMIC_RELAXED) & (bit)) != 0; } \
static inline void SetPage##uname(page_t* page) { __atomic_fetch_or(&page->flags, (bit), __ATOMIC_RELAXED); } \
static inline void ClearPage##uname(page_t* page) { __atomic_fetch_and(&page->flags, ~(bit), __ATOMIC_RELAXED); } \
static inline bool TestSetPage##uname(page_t* page) { return (__atomic_fetch_or(&page->flags, (bit), __ATOMIC_RELAXED) & (bit)) != 0; } \
static inline bool TestClearPage##uname(page_t* page) { return (__atomic_fetch_and(&page->flags, ~(bit), __ATOMIC_RELAXED) & (bit)) != 0; }

PAGE_FLAG(Undefined, PGFL_UNDEFINED)
PAGE_FLAG(Free, PGFL_FREE)
PAGE_FLAG(Slab, PGFL_SLAB)
PAGE_FLAG(Bad, PGFL_BAD_PAGE)
PAGE_FLAG(Reserved, PGFL_RESERVED)

#define PHYS2PFN(phys) ((phys) / PAGE_SIZE)
#define PFN2PHYS(pfn) ((pfn) * PAGE_SIZE)
#define V2PFN(virt) (PHYS2PFN((uint64_t)V2P((virt))))
#define PFN2V(pfn) (P2V(PFN2PHYS((pfn))))

/* Return 1 when failure, useful to avoid negation syntax in if statements */
/* If flags == 0, then PageCheck is a PROIBITION check - if any flag (masked) is active, it returns 1 */
/* If flags > 0, then PageCheck is a WHITELIST check - if there's at least one flag NOT present in the   given flags, it returns 1*/
static inline bool PageCheck(page_t* page, uint64_t mask, uint64_t flags) {
    uint64_t f = __atomic_load_n(&page->flags, __ATOMIC_RELAXED);
    if((f & mask) &~ (flags)) return 1;
    return 0;
}

static inline void PageAdopt(page_t* page, uint8_t order) {
    __atomic_fetch_and(&page->flags, PAGE_BUDDY_ADOPT_MASK, __ATOMIC_RELAXED);
    __atomic_store_n(&page->order, order, __ATOMIC_RELAXED);
}

extern page_t* g_page_arr;

static inline page_t* pg_get_arr(void) {
    return g_page_arr;
}

static inline page_t* pfn_to_page(uint64_t pfn) {
    return &g_page_arr[pfn];
}

static inline uint64_t page_to_pfn(page_t* page) {
    return page - g_page_arr;
}

uint64_t get_max_pfn(void);
void metadata_init(BootInfo* info);

#endif