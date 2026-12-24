/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef SPINLOCK_H
#define SPINLOCK_H

#include <stdint.h>
#include "spinlock_types.h"
#include "x64/rflags.h"

static inline void spin_init(spinlock_t *lock) {
    lock->lock = 0;
}

static inline void spin_lock(spinlock_t *lock) {
    for(;;) {
        if(!__atomic_exchange_n(&lock->lock, 1, __ATOMIC_ACQUIRE))
            return;
        while(__atomic_load_n(&lock->lock, __ATOMIC_RELAXED))
            __builtin_ia32_pause();
    }
}

static inline void spin_unlock(spinlock_t *lock) {
    __atomic_store_n(&lock->lock, 0, __ATOMIC_RELEASE);
}

static inline uint64_t spin_irqsave(spinlock_t *lock) {
    uint64_t rflags;
    __asm__ volatile("pushfq; popq %0; cli" : "=r"(rflags) :: "memory");
    spin_lock(lock);
    return rflags;
}

static inline void spin_irqrestore(spinlock_t *lock, uint64_t rflags) {
    spin_unlock(lock);
    __asm__ volatile("pushq %0; popfq" :: "r"(rflags) : "memory", "cc");
}

static inline uint64_t irqsave(void) {
    uint64_t rflags = read_rflags();
    __asm__ volatile("cli" ::: "memory");
    return rflags;
}

static inline void irqrestore(uint64_t rflags) {
    __asm__ volatile("pushq %0; popfq" :: "r"(rflags) : "memory", "cc");
}

static inline int spin_trylock(spinlock_t *lock) {
    return !__atomic_load_n(&lock->lock, __ATOMIC_RELAXED) &&
           !__atomic_exchange_n(&lock->lock, 1, __ATOMIC_ACQUIRE);
}

#endif // SPINLOCK_H