/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <zos/compile/limits.h>
#include <zos/fb.h>
#include <zos/mm/buddy.h>
#include <zos/mm/slub.h>
#include <zos/panic.h>
#include <zos/rng.h>
#include <zos/string.h>
#include <zos/sys/error.h>
#include <zos/tsc.h>
#include <zos/cpumask.h>
#include <zos/ipi.h>
#include <zos/x64/percpu.h>
#include <zos/spinlock.h>
#include "kmem_internal.h"

#ifdef SLUB_STRESS_TEST

#define SOAK_PASSES 100

typedef struct {
    void* obj;
    uint64_t tag;
    uint16_t cache_idx;
} slot_t;

#define SLOTS 512
static slot_t slots[MAX_SUPPORTED_CPUS][SLOTS];
#define XSLOTS 64
static uint64_t xslots[XSLOTS];

static kmem_cache_t* caches[4];
static const char* cache_names[4] = {
    [0] = "Stress32",
    [1] = "Stress64Poison",
    [2] = "Stress1024",
    [3] = "Stress2048"
};
static const size_t cache_sizes[4] = {
    [0] = 32,
    [1] = 64,
    [2] = 1024,
    [3] = 2048
};

static uint64_t arrived = 0;
static uint64_t done = 0;
typedef struct {
    rng_state_t rng;
} __attribute__((aligned(64))) cpu_rng_t;
static cpu_rng_t st[MAX_SUPPORTED_CPUS];
static uint32_t ncpus = 0;
static uint64_t runs[MAX_SUPPORTED_CPUS];
static uint64_t irq_runs = 0;
static csd_t irq_csd[MAX_SUPPORTED_CPUS];
#define ITERS (4096 * 16)

static void verify(uint32_t id, void* obj, uint64_t qwords, uint64_t tag) {
    uint64_t* p = (uint64_t*)obj;
    for(uint64_t j = 0; j < qwords; j++) {
        /* It is expected to see small visual artefacts due to the fact that the printf is always contended in case of errors
         * The panic should interrupt and stop any other printf before it can finish printing
         */
        if(p[j] != tag) {
            printf("\n@f[STRESS]: CPU %u found corruption at %x (size %x), qword %u: expected %x but found %x (written by CPU %u)", id, obj,
                qwords * sizeof(uint64_t), j, tag, p[j], p[j] >> 48);
            panic("slub stress: verify failed");
        }
    }
}

static void verify_and_free(uint32_t id, uint32_t slot) {
    uint16_t c = slots[id][slot].cache_idx;
    verify(id, slots[id][slot].obj, cache_sizes[c] / sizeof(uint64_t), slots[id][slot].tag);
    kmem_cache_free(caches[c], slots[id][slot].obj);
    slots[id][slot].obj = NULL;
}

static void kverify_and_free(uint32_t id, uint32_t slot) {
    uint64_t qwords = slots[id][slot].cache_idx;
    verify(id, slots[id][slot].obj, qwords, slots[id][slot].tag);
    kfree(slots[id][slot].obj);
    slots[id][slot].obj = NULL;
}

static void fill_pattern(void* obj, uint64_t qwords, uint64_t tag) {
    uint64_t* p = (uint64_t*)obj;
    for(uint64_t j = 0; j < qwords; j++) {
        p[j] = tag;
    }
}

#define XTAG_SALT 0x5A5A5A5A5A5A5A5AULL
static void consume_xslot(uint32_t id, uint64_t val) {
    uint16_t c = val & 0xF;
    void* obj = (void*)(val & ~0xFULL);
    verify(id, obj, cache_sizes[c] / sizeof(uint64_t), (uint64_t)obj ^ XTAG_SALT);
    kmem_cache_free(caches[c], obj);
}

static void kconsume_xslot(uint32_t id, uint64_t val) {
    uint64_t* p = (uint64_t*)val;
    uint64_t qwords = p[0];
    if(qwords > 256 || qwords == 0) panic("slub stress: qwords exceed viable range in kmem branch");
    verify(id, p + 1, qwords - 1, val ^ XTAG_SALT);
    kfree(p);
}

static void irq_fn(void* arg) {
    (void)arg;
    void* obj[4];
    for(uint8_t j = 0; j < 4; j++) {
        obj[j] = kmem_cache_alloc(caches[j]);
        if(obj[j] != NULL) {
            fill_pattern(obj[j], cache_sizes[j] / sizeof(uint64_t), (1ULL << 63) | j);
        }   
    }
    for(uint8_t j = 0; j < 4; j++) {
        if(obj[j] != NULL) {
            verify(0, obj[j], cache_sizes[j] / sizeof(uint64_t), (1ULL << 63) | j);
            kmem_cache_free(caches[j], obj[j]);
        }
    }
    __atomic_fetch_add(&irq_runs, 1, __ATOMIC_ACQ_REL);
}

static void worker(void* arg) {
    bool irq_mode = (arg != NULL);
    __atomic_fetch_add(&arrived, 1, __ATOMIC_ACQ_REL);
    uint64_t deadline = timeout_ms(5000);
    while(__atomic_load_n(&arrived, __ATOMIC_ACQUIRE) < __atomic_load_n(&ncpus, __ATOMIC_ACQUIRE)) {
        if(rdtsc() > deadline) panic("slub stress: rendezvous barrier timed out");
        __builtin_ia32_pause();
    }
    uint32_t id = get_percpu()->cpu_id;
    for(int i = 0; i < ITERS; i++) {
        if(irq_mode && (id != 0) && (i % 64 == 0)) {
            ipi_call_async(0, &irq_csd[id], irq_fn, NULL);
        }
        uint16_t pct = ((i / 4096) % 2 == 0) ? 75 : 25;
        uint32_t s = rand_r(&st[id].rng) % SLOTS;
        uint16_t r = rand_r(&st[id].rng) % 100;
        if(slots[id][s].obj == NULL) {
            if(r < pct) {
                uint16_t c = rand_r(&st[id].rng) % 4;
                void* obj = kmem_cache_alloc(caches[c]);
                if(obj == NULL) continue;
                uint64_t tag = ((uint64_t)id << 48) | (i + 1);
                fill_pattern(obj, cache_sizes[c] / sizeof(uint64_t), tag);
                slots[id][s].obj = obj;
                slots[id][s].tag = tag;
                slots[id][s].cache_idx = c;
            }
        } else {
            if(r >= pct) {
                if(rand_r(&st[id].rng) % 4 == 0) {
                    void* obj = slots[id][s].obj;
                    uint16_t c = slots[id][s].cache_idx;
                    verify(id, obj, cache_sizes[c] / sizeof(uint64_t), slots[id][s].tag);
                    uint64_t tag = (uint64_t)obj ^ XTAG_SALT;
                    fill_pattern(obj, cache_sizes[c] / sizeof(uint64_t), tag);
                    uint64_t val = (uint64_t)obj | c;
                    uint64_t old = __atomic_exchange_n(&xslots[rand_r(&st[id].rng) % XSLOTS], val, __ATOMIC_ACQ_REL);
                    slots[id][s].obj = NULL;
                    if(old != 0) {
                        consume_xslot(id, old);
                    }
                } else {
                    verify_and_free(id, s);
                }
            }
        }
    }
    for(int i = 0; i < SLOTS; i++) {
        if(slots[id][i].obj == NULL) continue;
        verify_and_free(id, i);
    }
    runs[id]++;
    __atomic_fetch_add(&done, 1, __ATOMIC_RELEASE);
}

static void kmalloc_worker(void* arg) {
    (void)arg;
    __atomic_fetch_add(&arrived, 1, __ATOMIC_ACQ_REL);
    uint64_t deadline = timeout_ms(5000);
    while(__atomic_load_n(&arrived, __ATOMIC_ACQUIRE) < __atomic_load_n(&ncpus, __ATOMIC_ACQUIRE)) {
        if(rdtsc() > deadline) panic("slub stress: rendezvous barrier timed out");
        __builtin_ia32_pause();
    }
    uint32_t id = get_percpu()->cpu_id;
    for(int i = 0; i < ITERS; i++) {
        uint16_t pct = ((i / 4096) % 2 == 0) ? 75 : 25;
        uint32_t s = rand_r(&st[id].rng) % SLOTS;
        uint16_t r = rand_r(&st[id].rng) % 100;
        if(slots[id][s].obj == NULL) {
            if(r < pct) {
                uint64_t size = 1 + rand_r(&st[id].rng) % 2048;
                void* obj = kmalloc(size);
                if(obj == NULL) continue;
                if((uintptr_t)obj % 16 != 0) panic("slub stress: unaligned obj in kmem branch");
                uint64_t tag = ((uint64_t)id << 48) | (i + 1);
                uint64_t qwords = (size + sizeof(uint64_t) - 1) / sizeof(uint64_t);
                fill_pattern(obj, qwords, tag);
                slots[id][s].obj = obj;
                slots[id][s].tag = tag;
                slots[id][s].cache_idx = qwords;
            }
        } else {
            if(r >= pct) {
                if(rand_r(&st[id].rng) % 4 == 0) {
                    void* obj = slots[id][s].obj;
                    uint64_t* p = (uint64_t*)obj;
                    uint16_t qwords = slots[id][s].cache_idx;
                    verify(id, obj, qwords, slots[id][s].tag);
                    fill_pattern(p + 1, qwords - 1, (uint64_t)p ^ XTAG_SALT);
                    p[0] = qwords;
                    uint64_t old = __atomic_exchange_n(&xslots[rand_r(&st[id].rng) % XSLOTS], (uint64_t)p, __ATOMIC_ACQ_REL);
                    slots[id][s].obj = NULL;
                    if(old != 0) {
                        kconsume_xslot(id, old);
                    }
                } else {
                    kverify_and_free(id, s);
                }
            }
        }
    }
    for(int i = 0; i < SLOTS; i++) {
        if(slots[id][i].obj == NULL) continue;
        kverify_and_free(id, i);
    }
    runs[id]++;
    __atomic_fetch_add(&done, 1, __ATOMIC_RELEASE);
}


void slub_smp_test(void) {
    uint64_t total_pages = buddy_available_pages();
    int cpu;
    ncpus = 0;
    for_each_cpu(cpu, &cpu_online_mask) {
        ncpus++;
        uint64_t base_seed = rdtsc();
        srand_r(&st[cpu].rng, base_seed);
        printf("\n@i[%d]: Seed %x", (int64_t)cpu, base_seed);
    }
    for(int i = 0; i < SOAK_PASSES; i++) {
        uint64_t brief_pages = buddy_available_pages();
        for(uint8_t i = 0; i < 4; i++) {
            caches[i] = kmem_cache_create(cache_names[i], cache_sizes[i], 16, (i == 1) ? SLAB_POISON : 0);
            if(caches[i] == NULL) {
                panic("slub stress: failure on allocation");
            }
        }
        arrived = 0;
        done = 0;
        void* arg = (i % 2 != 0) ? (void*)1 : NULL;
        ipi_call_many(&cpu_online_mask, worker, arg, false);
        if(arg == NULL) {
            uint64_t rflags = irqsave();
            worker(arg);
            irqrestore(rflags);
        } else worker(arg);
        uint64_t deadline = timeout_ms(5000);
        while(__atomic_load_n(&done, __ATOMIC_ACQUIRE) < __atomic_load_n(&ncpus, __ATOMIC_ACQUIRE)) {
            if(rdtsc() > deadline) panic("slub stress: rendezvous barrier timed out on BSP");
            __builtin_ia32_pause();
        }
        if(i == SOAK_PASSES - 2) {
            for(uint16_t c = 0; c < 4; c++) {
                printf("\n@i[SLUB]: %s", cache_names[c]);
                spin_stat_print(&caches[c]->lock);
            }
        }
        deadline = timeout_ms(5000);
        for_each_cpu(cpu, &cpu_online_mask) {
            while(__atomic_load_n(&irq_csd[cpu].flags, __ATOMIC_ACQUIRE) & CSD_BUSY) {
                if(rdtsc() > deadline) panic("slub stress: csd rendezvous barrier timed out on BSP");
                __builtin_ia32_pause();
            }
        }
        for(uint32_t j = 0; j < XSLOTS; j++) {
            uint64_t val = __atomic_exchange_n(&xslots[j], 0, __ATOMIC_ACQ_REL);
            if(val != 0) consume_xslot(0, val);
        }
        for(uint16_t c = 0; c < 4; c++) {
            slub_audit(caches[c]);
            if(kmem_cache_destroy(caches[c]) == false) {
                panic("slub stress: fail on destroy");
            }
        }
        if(brief_pages != buddy_available_pages()) {
            panic("slub stress: memory leak in soak");
        }
        if(i % 20 == 0) printf("\n@i[SLUB]: Round #%u", (uint64_t)i); 
    }
    if(irq_runs == 0) panic("slub stress: no irq runs registered");
    printf("\n@i[SLUB]: BSP was interrupted %x times", irq_runs);
    if(total_pages != buddy_available_pages()) {
        panic("slub stress: memory leak");
    }
    for_each_cpu(cpu, &cpu_online_mask) {
        if(runs[cpu] != SOAK_PASSES) {
            panic("slub stress: cpu executed less than expected");
        }
    }
    for(int i = 0; i < SOAK_PASSES; i++) {
        arrived = 0;
        done = 0;
        ipi_call_many(&cpu_online_mask, kmalloc_worker, NULL, false);
        uint64_t rflags = irqsave();
        kmalloc_worker(NULL);
        irqrestore(rflags);
        uint64_t deadline = timeout_ms(5000);
        while(__atomic_load_n(&done, __ATOMIC_ACQUIRE) < __atomic_load_n(&ncpus, __ATOMIC_ACQUIRE)) {
            if(rdtsc() > deadline) panic("slub stress: rendezvous barrier timed out on BSP in kmem branch");
            __builtin_ia32_pause();
        }
        for(uint32_t j = 0; j < XSLOTS; j++) {
            uint64_t val = __atomic_exchange_n(&xslots[j], 0, __ATOMIC_ACQ_REL);
            if(val != 0) kconsume_xslot(0, val);
        }
        kmalloc_audit();
        if(i % 20 == 0) printf("\n@i[SLUB]: Round #%u", (uint64_t)i); 
    }
}

#endif
