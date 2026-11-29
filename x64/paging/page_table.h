/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef MM_INTERNAL_PAGE_TABLE_H
#define MM_INTERNAL_PAGE_TABLE_H

#include <stdint.h>

#define PG_PRESENT          (1ULL << 0)
#define PG_WRITABLE         (1ULL << 1)
#define PG_US               (1ULL << 2)
#define PG_PWT              (1ULL << 3)
#define PG_PCD              (1ULL << 4)
#define PG_ACCESSED         (1ULL << 5)
#define PG_DIRTY            (1ULL << 6)
#define PG_SIZE             (1ULL << 7)
#define PG_PAT_PTE          (1ULL << 7)
#define PG_PAT_HUGE         (1ULL << 12)
#define PG_GLOBAL           (1ULL << 8)
#define PG_NO_EXEC          (1ULL << 63)

#define PML4_INDEX(va)   (((uint64_t)(va) >> 39) & 0x1FF)
#define PDPT_INDEX(va)   (((uint64_t)(va) >> 30) & 0x1FF)
#define PD_INDEX(va)     (((uint64_t)(va) >> 21) & 0x1FF)
#define PT_INDEX(va)     (((uint64_t)(va) >> 12) & 0x1FF)

#define PTE_IS_PRESENT(entry) (((entry) & PG_PRESENT) != 0)

typedef struct {
    uint64_t entries[512];
} page_table_t;

#endif