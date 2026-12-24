/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef SPINLOCK_H
#define SPINLOCK_H

#include <stdint.h>
#include "fb.h"
#include "spinlock_types.h"
#include "x64/rflags.h"
#include "tsc.h"

static inline void spin_init(spinlock_t *lock) {
    lock->lock = 0;
    #ifdef LOCK_STATS
        lock->stats = (lock_stats_t){0};
    #endif
}

#ifdef LOCK_STATS
    static inline void spin_stat_acquired(spinlock_t *lock, uint64_t wait) {
        lock->stats.acquisitions++;
        if(wait != 0) {
            lock->stats.contended++;
            lock->stats.wait_total += wait;
            if(lock->stats.wait_max < wait) lock->stats.wait_max = wait;
        }
        lock->stats.acquired_at = rdtsc();
    }

    static inline void spin_stat_release(spinlock_t *lock) {
        uint64_t hold = rdtsc() - lock->stats.acquired_at;
        lock->stats.hold_total += hold;
        if(lock->stats.hold_max < hold) lock->stats.hold_max = hold;
    }

    static inline void spin_stat_print(spinlock_t *lock) {
        lock_stats_t stats = lock->stats;
        uint64_t conteded_perc = 0;
        uint64_t medium_hold = 0;
        if(stats.acquisitions != 0) {
            conteded_perc = (stats.contended * 100) / stats.acquisitions;
            medium_hold = stats.hold_total / stats.acquisitions;
        }
        uint64_t medium_wait = 0;
        if(stats.contended != 0) {
            medium_wait = stats.wait_total / stats.contended;
        }
        printf("\n@i[LOCK]@t: Acquisitions: %u | Contended: %u"
            "\n Total wait: %u TSC | Max wait: %u TSC | Medium wait: %u TSC"
            "\n Total Hold: %u TSC | Max hold: %u TSC | Medium hold: %u TSC"
            "\n Contended %%: %u",
            stats.acquisitions, stats.contended,
            stats.wait_total, stats.wait_max, medium_wait,
            stats.hold_total, stats.hold_max, medium_hold,
            conteded_perc);
    }
#endif

static inline void spin_lock(spinlock_t *lock) {
    if(!__atomic_exchange_n(&lock->lock, 1, __ATOMIC_ACQUIRE)) {
        #ifdef LOCK_STATS
            spin_stat_acquired(lock, 0);
        #endif
        return;
    }
    #ifdef LOCK_STATS
        uint64_t t0 = rdtsc();
    #endif
    do {
        while(__atomic_load_n(&lock->lock, __ATOMIC_RELAXED))
            __builtin_ia32_pause();
    } while(__atomic_exchange_n(&lock->lock, 1, __ATOMIC_ACQUIRE));
    #ifdef LOCK_STATS
        spin_stat_acquired(lock, rdtsc() - t0);
    #endif
}

static inline void spin_unlock(spinlock_t *lock) {
    #ifdef LOCK_STATS
        spin_stat_release(lock);
    #endif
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
    int ret = !__atomic_load_n(&lock->lock, __ATOMIC_RELAXED) && !__atomic_exchange_n(&lock->lock, 1, __ATOMIC_ACQUIRE);
    #ifdef LOCK_STATS
        if(ret) spin_stat_acquired(lock, 0);
    #endif
    return ret;
}

#ifdef LOCK_STATS
    static inline void spin_stat_reset(spinlock_t *lock) {
        uint64_t rflags = spin_irqsave(lock);
        uint64_t acq = lock->stats.acquired_at;
        lock->stats = (lock_stats_t){0};
        lock->stats.acquired_at = acq;
        spin_irqrestore(lock, rflags);
    }
#endif

#endif // SPINLOCK_H