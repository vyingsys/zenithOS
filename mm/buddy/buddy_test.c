/* SPDX-License-Identifier: GPL-2.0-only */
#include "internal.h"
#include <zos/cpumask.h>
#include <zos/ipi.h>
#include <zos/x64/percpu.h>
#include <zos/x64/smp.h>
#include <zos/spinlock.h>
#include <zos/tsc.h>
#include <zos/panic.h>
#include <zos/fb.h>
#include <zos/rng.h>

#ifdef BUDDY_STRESS_TEST

static uint64_t arrived = 0;
static uint64_t done = 0;
static uint64_t ncpus = 0;
static uint64_t runs[MAX_SUPPORTED_CPUS];

typedef struct {
    void* addr;
    uint64_t tag;
    uint8_t order;
} alloc_t;
#define SLOTS 96
static alloc_t slots[MAX_SUPPORTED_CPUS][SLOTS];

typedef struct {
    rng_state_t rng;
} __attribute__((aligned(64))) cpu_rng_t;
static cpu_rng_t st[MAX_SUPPORTED_CPUS];

#define XSLOTS 64
static uint64_t xslots[XSLOTS];

static void slot_free(uint32_t id, uint64_t slot) {
    buddy_free(slots[id][slot].addr, slots[id][slot].order);
    slots[id][slot].addr = NULL;
}

static void verify(uint32_t id, void* addr, uint8_t order, uint64_t tag) {
    uint64_t qwords = ((uint64_t)PAGE_SIZE << order) / sizeof(uint64_t);
    uint64_t* p = (uint64_t* )addr;
    for(uint64_t j = 0; j < qwords; j += PAGE_SIZE / sizeof(uint64_t)) {
        /* It is expected to see small visual artefacts due to the fact that the printf is always contended in case of errors
         * The panic should interrupt and stop any other printf before it can finish printing
         */
        if(p[j] != tag) {
            printf("\n@f[STRESS]: CPU %u found corruption at %x (with order %u), page %u: expected %x but found %x (written by CPU %u)", id, addr, order,
                    j / (PAGE_SIZE / sizeof(uint64_t)), tag, p[j], p[j] >> 48);
            panic("buddy stress: verify failed");
        }
    }
}

static void verify_and_free(uint32_t id, uint64_t slot) {
    verify(id, slots[id][slot].addr, slots[id][slot].order, slots[id][slot].tag);
    slot_free(id, slot);
}

static void fill_pattern(void* addr, uint8_t order, uint64_t tag) {
    uint64_t qwords = ((uint64_t)PAGE_SIZE << order) / sizeof(uint64_t);
    uint64_t* p = (uint64_t*)addr;
    for(uint64_t j = 0; j < qwords; j += PAGE_SIZE / sizeof(uint64_t)) {
        p[j] = tag;
    }
}

#define XTAG_SALT 0x5A5A5A5A5A5A5A5AULL
static void consume_xslot(uint32_t id, uint64_t val) {
    uint8_t order = val & (PAGE_SIZE - 1);
    void* addr = (void*)(val & ~((uint64_t)PAGE_SIZE - 1));
    verify(id, addr, order, (uint64_t)addr ^ XTAG_SALT);
    buddy_free(addr, order);
}

static csd_t irq_csd[MAX_SUPPORTED_CPUS];
static uint64_t irq_runs = 0;

static void irq_fn(void* arg) {
    (void)arg;
    void* block[4];
    for(uint8_t j = 0; j < 4; j++) {
        block[j] = buddy_alloc(j, ZONE_NORMAL);
        if(block[j] != NULL) {
            fill_pattern(block[j], j, (1ULL << 63) | j);
        }   
    }
    for(uint8_t j = 0; j < 4; j++) {
        if(block[j] != NULL) {
            verify(0, block[j], j, (1ULL << 63) | j);
            buddy_free(block[j], j);
        }
    }
    __atomic_fetch_add(&irq_runs, 1, __ATOMIC_ACQ_REL);
}

#define ITERS 100000
static void worker(void* arg) {
    bool irq_mode = (arg != NULL);
    __atomic_fetch_add(&arrived, 1, __ATOMIC_ACQ_REL);
    uint64_t deadline = timeout_ms(5000);
    while(__atomic_load_n(&arrived, __ATOMIC_ACQUIRE) < __atomic_load_n(&ncpus, __ATOMIC_ACQUIRE)) {
        if(rdtsc() > deadline) panic("buddy stress: rendezvous barrier timed out");
        __builtin_ia32_pause();
    }
    uint32_t id = get_percpu()->cpu_id;
    for(int i = 0; i < ITERS; i++) {
        if(irq_mode && (id != 0) && (i % 64 == 0)) {
            ipi_call_async(0, &irq_csd[id], irq_fn, NULL);
        }
        uint64_t slot = rand_r(&st[id].rng) % SLOTS;
        if(slots[id][slot].addr == NULL) {
            uint8_t order = rand_r(&st[id].rng) % 4;
            void* addr = buddy_alloc(order, ZONE_NORMAL);
            if(addr == NULL) continue;
            uint64_t tag = ((uint64_t)id << 48) | ((uint64_t)i + 1);
            fill_pattern(addr, order, tag);
            slots[id][slot].addr = addr;
            slots[id][slot].order = order;
            slots[id][slot].tag = tag;
        } else {
            if(rand_r(&st[id].rng) % 4 == 0) {
                void* addr = slots[id][slot].addr;
                uint8_t order = slots[id][slot].order;
                verify(id, addr, order, slots[id][slot].tag);
                uint64_t tag = (uint64_t)addr ^ XTAG_SALT;
                fill_pattern(addr, order, tag);
                uint64_t val = (uint64_t)addr | order;
                uint64_t old = __atomic_exchange_n(&xslots[rand_r(&st[id].rng) % XSLOTS], val, __ATOMIC_ACQ_REL);
                slots[id][slot].addr = NULL;
                if(old != 0) {
                    consume_xslot(id, old);
                }
            } else {
                verify_and_free(id, slot);
            }
        }
    }
    for(int i = 0; i < SLOTS; i++) {
        if(slots[id][i].addr != NULL) {
            verify_and_free(id, i);
        }
    }
    runs[id]++;
    __atomic_fetch_add(&done, 1, __ATOMIC_RELEASE);
}

static buddy_snapshot_t s0;
static buddy_snapshot_t s1;

#define SOAK_PASSES 10

void buddy_smp_test(void) {
    int cpu;
    ncpus = 0;
    for_each_cpu(cpu, &cpu_online_mask) {
        ncpus++;
        uint64_t base_seed = rdtsc();
        srand_r(&st[cpu].rng, base_seed);
        printf("\n@i[%d]: Seed %x", (int64_t)cpu, base_seed);
    }
    buddy_snapshot_take(&s0);
    for(int i = 0; i < SOAK_PASSES; i++) {
        arrived = 0;
        done = 0;
        buddy_lock_stats_reset();
        void* arg = (i % 2 != 0) ? (void*)1 : NULL;
        ipi_call_many(&cpu_online_mask, worker, arg, false);
        if(arg == NULL) {
            uint64_t rflags = irqsave();
            worker(arg);
            irqrestore(rflags);
        } else worker(arg);
        uint64_t deadline = timeout_ms(5000);
        while(__atomic_load_n(&done, __ATOMIC_ACQUIRE) < __atomic_load_n(&ncpus, __ATOMIC_ACQUIRE)) {
            if(rdtsc() > deadline) panic("buddy stress: rendezvous barrier timed out on BSP");
            __builtin_ia32_pause();
        }
        if(i == SOAK_PASSES - 2) buddy_lock_stats_print();
        for(uint32_t i = 0; i < XSLOTS; i++) {
            uint64_t val = __atomic_exchange_n(&xslots[i], 0, __ATOMIC_ACQ_REL);
            if(val != 0) consume_xslot(0, val);
        }
        buddy_audit();
        buddy_snapshot_take(&s1);
        if(buddy_snapshot_equal(&s0, &s1) == false) panic("buddy stress: mismatch between snapshots");
        printf("\n@i[BUDDY]: Round #%d passed", (int64_t)i);
    }
    if(irq_runs == 0) panic("buddy stress: no irq runs registered");
    printf("\n@i[BUDDY]: BSP was interrupted %x times", irq_runs);

    for_each_cpu(cpu, &cpu_online_mask) {
        if(runs[cpu] != SOAK_PASSES) panic("buddy stress: did not run enough times");
    }
}

#endif
