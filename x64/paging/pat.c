/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <zos/paging/pat.h>

const uint8_t pat_hw[8] = {
    0x06, 0x01, 0x07, 0x00, 0x06, 0x05, 0x07, 0x04
};

const uint8_t pat_idx[CACHE_COUNT] = {
    [CACHE_WB] = 0,
    [CACHE_WC] = 1,
    [CACHE_UCM] = 2,
    [CACHE_UC] = 3,
    [CACHE_WP] = 5,
    [CACHE_WT] = 7,
};

const cache_types_t pat_idx_code[8] = {
    [0] = CACHE_WB,
    [1] = CACHE_WC,
    [2] = CACHE_UCM,
    [3] = CACHE_UC,
    [4] = CACHE_WB,
    [5] = CACHE_WP,
    [6] = CACHE_UCM,
    [7] = CACHE_WT,
};
