/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef MM_INTERNAL_EPA_H
#define MM_INTERNAL_EPA_H

#include "../page_table.h"

#define PG_UNCACHEABLE (PG_PWT | PG_PCD)
#define PG_WC (PG_PWT)
/* Only works on 4K pages */
/* It "works" because EPA never use PAT */
#define PG_ADDR_MASK        0x000FFFFFFFFFF000ULL
#define PTE_GET_ADDR(entry)   ((entry) & PG_ADDR_MASK)

#define INTERMEDIATE_FLAGS_MASK(flags) \
    (PG_PRESENT | ((flags) & (PG_WRITABLE | PG_US)))

static inline uint64_t PDPT_FLAGS_MASK(uint64_t flags) {
    if(flags & PG_SIZE) {
        return flags & (PG_PRESENT | PG_WRITABLE | PG_US | PG_PAT_HUGE | PG_PWT | PG_PCD | PG_ACCESSED | PG_DIRTY | PG_SIZE | PG_GLOBAL | PG_NO_EXEC);
    }
    return INTERMEDIATE_FLAGS_MASK(flags);
}

static inline uint64_t PD_FLAGS_MASK(uint64_t flags) {
    if(flags & PG_SIZE) {
        return flags & (PG_PRESENT | PG_WRITABLE | PG_US | PG_PAT_HUGE | PG_PWT | PG_PCD | PG_ACCESSED | PG_DIRTY | PG_SIZE | PG_GLOBAL | PG_NO_EXEC);
    }
    return INTERMEDIATE_FLAGS_MASK(flags);
}

static inline uint64_t PT_FLAGS_MASK(uint64_t flags) {
    return flags & (PG_PRESENT | PG_WRITABLE | PG_US | PG_PAT_PTE | PG_PWT | PG_PCD | PG_ACCESSED | PG_DIRTY | PG_GLOBAL | PG_NO_EXEC);
}

#endif