/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef KERNEL_PROFILING_H
#define KERNEL_PROFILING_H

/* Exclusive to AMD functions with rdpru flag active */
static inline uint64_t read_mperf(void) {
    uint32_t low, high;
    asm volatile("rdpru" : "=a"(low), "=d"(high) : "c"(1));
    return ((uint64_t)high << 32) | low;
}

#endif