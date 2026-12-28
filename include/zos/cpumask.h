/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef CPUMASK_H
#define CPUMASK_H

#define CPUMASK_WORDS ((MAX_SUPPORTED_CPUS + 63) / 64)

#include <stdint.h>
#include <stdbool.h>
#include <zos/sys/bug.h>

extern uint32_t nr_cpu_ids;

typedef struct cpumask {
    uint64_t bits[CPUMASK_WORDS];
} cpumask_t;

extern cpumask_t cpu_online_mask;

static inline void cpumask_zero(cpumask_t* mask) {
    for(uint32_t i = 0; i < CPUMASK_WORDS; i++) {
        mask->bits[i] = 0ULL;
    }
}

static inline void cpumask_copy(cpumask_t* dst, const cpumask_t* src) {
    for(uint32_t i = 0; i < CPUMASK_WORDS; i++) {
        dst->bits[i] = src->bits[i];
    }
}

static inline void cpumask_set_cpu(uint32_t cpu, cpumask_t* mask) {
    BUG_ON(cpu >= nr_cpu_ids);
    uint32_t word = cpu / 64;
    __atomic_fetch_or(&mask->bits[word], 1ULL << (cpu % 64), __ATOMIC_RELEASE);
}

static inline void cpumask_clear_cpu(uint32_t cpu, cpumask_t* mask) {
    BUG_ON(cpu >= nr_cpu_ids);
    uint32_t word = cpu / 64;
    __atomic_fetch_and(&mask->bits[word], ~(1ULL << (cpu % 64)), __ATOMIC_RELEASE);
}

static inline void __cpumask_set_cpu(uint32_t cpu, cpumask_t* mask) {
    BUG_ON(cpu >= nr_cpu_ids);
    uint32_t word = cpu / 64;
    mask->bits[word] |= 1ULL << (cpu % 64);
}

static inline void __cpumask_clear_cpu(uint32_t cpu, cpumask_t* mask) {
    BUG_ON(cpu >= nr_cpu_ids);
    uint32_t word = cpu / 64;
    mask->bits[word] &= ~(1ULL << (cpu % 64));
}

static inline bool cpumask_test_cpu(uint32_t cpu, const cpumask_t* mask) {
    BUG_ON(cpu >= nr_cpu_ids);
    uint32_t word = cpu / 64;
    return __atomic_load_n(&mask->bits[word], __ATOMIC_ACQUIRE) & (1ULL << (cpu % 64));
}

static inline bool cpumask_and(cpumask_t* dst, const cpumask_t* a, const cpumask_t* b) {
    uint64_t acc = 0;
    for(uint32_t i = 0; i < CPUMASK_WORDS; i++) {
        uint64_t w = __atomic_load_n(&a->bits[i], __ATOMIC_ACQUIRE) & __atomic_load_n(&b->bits[i], __ATOMIC_ACQUIRE);
        dst->bits[i] = w;
        acc = acc | w;
    }
    return acc != 0;
}

static inline uint32_t cpumask_next(int prev, const cpumask_t* mask) {
    uint32_t start = prev + 1;
    if(start >= nr_cpu_ids) return nr_cpu_ids;
    uint32_t i = start / 64;
    uint64_t w = __atomic_load_n(&mask->bits[i], __ATOMIC_ACQUIRE) & (~0ULL << (start % 64));
    while(1) {
        if(w != 0) return i * 64 + __builtin_ctzll(w);
        i++;
        if((i * 64) >= nr_cpu_ids) return nr_cpu_ids;
        w = __atomic_load_n(&mask->bits[i], __ATOMIC_ACQUIRE);
    }
}

#define for_each_cpu(cpu, mask) for((cpu) = cpumask_next(-1, (mask)); (uint32_t)(cpu) < nr_cpu_ids; (cpu) = cpumask_next((cpu), (mask)))

#endif