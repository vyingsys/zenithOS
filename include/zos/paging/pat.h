/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef MM_PAGE_ATTRIBUTE_TABLE_H
#define MM_PAGE_ATTRIBUTE_TABLE_H

#include <stdint.h>

typedef enum {
    CACHE_WB,
    CACHE_WC,
    CACHE_UCM,
    CACHE_UC,
    CACHE_WP,
    CACHE_WT,
    CACHE_COUNT
} cache_types_t;

extern const uint8_t pat_hw[8];
extern const uint8_t pat_idx[CACHE_COUNT];
extern const cache_types_t pat_idx_code[8];

static inline uint64_t compute_pat(void) {
    uint64_t pat = 0;
    for(int i = 0; i < 8; i++)
        pat |= (uint64_t)pat_hw[i] << (8 * i);
    return pat;
}

#endif