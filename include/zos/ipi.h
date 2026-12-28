/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef IPI_H
#define IPI_H

#include <stdint.h>
#include <stddef.h>
#include <zos/cpumask.h>

#define CSD_BUSY (1ULL << 0)

typedef struct csd {
    struct csd* next;
    void (*func)(void* arg);
    void* arg;
    uint64_t flags;
} __attribute__((aligned(32))) csd_t;

#define CSD_INIT { .next = NULL, .func = NULL, .arg = NULL, .flags = 0 }

int ipi_call(uint32_t dest_id, void (*func)(void* arg), void* arg);
int ipi_call_async(uint32_t dest_id, csd_t* csd, void (*func)(void* arg), void* arg);
void ipi_call_many(const cpumask_t* mask, void (*func)(void* arg), void* arg, bool wait);
void ipi_on_each_cpu(void (*func)(void* arg), void* arg, bool wait);
bool ipi_ready(void);

#ifdef IPI_TEST
    #include <stdbool.h>
    typedef struct {
        uint64_t irq_runs; /* handler invocations on that CPU */
        uint64_t empty_runs; /* ...that found an empty list (stale IPI) */
        uint64_t batch_total; /* csd executed through the handler */
        uint64_t batch_max; /* biggest batch in a single handler run */
        uint64_t ipis_sent; /* IPIs actually sent to that CPU */
    } ipi_stats_t;
    struct percpu_t;
    void ipi_stats_get(uint32_t cpu, ipi_stats_t* out);
    void ipi_stats_reset(uint32_t cpu);
    bool ipi_selftest(void);
    void ipi_test_ap_poll(struct percpu_t* cpu);
#endif

#endif