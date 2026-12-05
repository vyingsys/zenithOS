/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef PERCPU_H
#define PERCPU_H

#include <stdint.h>
#include <stddef.h>

typedef enum {
    CPU_INITIALISED = 0x1
} cpu_flags_e;

struct tss;
struct sched_percpu;
struct ipi_queue;
struct kmem_cache;

typedef struct percpu_t {
    struct percpu_t* self;
    uint64_t kernel_rsp;
    uint64_t user_rsp_stack;
    uint16_t cpu_id;
    uint64_t apic_id;

    struct tss* tss;
    struct sched_percpu* sched;
    struct ipi_queue* ipi_queue;

    /* Accessed only via __atomic__* builtins */
    uint8_t online;
    uint64_t ticks;
    uint16_t flags;

    struct kmem_cache* cache[9];
} __attribute__((aligned(64))) percpu_t;

_Static_assert(offsetof(percpu_t, self) == 0, "gs:0 (get_percpu)");
_Static_assert(offsetof(percpu_t, kernel_rsp) == 8, "gs:8 (syscall.asm)");
_Static_assert(offsetof(percpu_t, user_rsp_stack) == 16, "gs:16 (syscall.asm)");

static inline percpu_t* get_percpu(void) {
    percpu_t* self;
    asm volatile("movq %%gs:0, %0" : "=r"(self));
    return self;
}

/* Function specific to CPUs with rdpid flag active.
 * Causes #UD on CPUs with rdpid flag inactive .
 * Valid only after msr_init(): TSC_AUX is 0 on boot */
static inline uint32_t get_cpu_id(void) {
    uint32_t cpu_id;
    asm volatile("rdpid %0" : "=r"(cpu_id));
    return cpu_id;
}

#endif