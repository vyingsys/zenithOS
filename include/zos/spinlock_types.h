/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef SPINLOCK_TYPES_H
#define SPINLOCK_TYPES_H

#include <stdint.h>

#ifdef LOCK_STATS
    typedef struct {
        uint64_t acquisitions;
        uint64_t contended;
        uint64_t wait_total, wait_max;
        uint64_t hold_total, hold_max;
        uint64_t acquired_at;
    } lock_stats_t;
#endif

typedef struct {
    union {
        uint32_t val;
        struct {
            uint16_t serving;
            uint16_t next;
        };
    };
    #ifdef LOCK_STATS
        __attribute__((aligned(64))) lock_stats_t stats;
    #endif
} __attribute__((aligned(64))) spinlock_t;

#endif