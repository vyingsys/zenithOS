/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef X64_PERCPU_H
#define X64_PERCPU_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <zos/cpumask.h>

typedef enum {
    CPU_INITIALISED = 0x1,
} cpu_flags_e;

struct tss;
struct gdt_table;
struct ipi_queue;
struct irq_desc_list;

typedef struct percpu_t {
    struct percpu_t* self;
    uint64_t kernel_rsp;
    uint64_t user_rsp_stack;
    uint16_t cpu_id;
    uint32_t apic_id;

    struct tss* tss;
    struct gdt_table* gdt;
    struct ipi_queue* ipi_queue;
    struct irq_desc_list* irq_list;

    /* Accessed only via __atomic_* builtins */
    uint64_t ticks;
    uint16_t flags;
} __attribute__((aligned(64))) percpu_t;
_Static_assert(offsetof(percpu_t, self) == 0, "gs:0 (get_percpu)");
_Static_assert(offsetof(percpu_t, kernel_rsp) == 8, "gs:8 (syscall.asm)");
_Static_assert(offsetof(percpu_t, user_rsp_stack) == 16, "gs:16 (syscall.asm)");

static inline percpu_t* get_percpu(void) {
    percpu_t* self;
    asm volatile("movq %%gs:0, %0" : "=r"(self));
    return self;
}

static inline void cpu_set_initialised(percpu_t* cpu) {
    __atomic_fetch_or(&cpu->flags, CPU_INITIALISED, __ATOMIC_RELEASE);
}

static inline void cpu_set_online(percpu_t* cpu) {
    cpumask_set_cpu(cpu->cpu_id, &cpu_online_mask);
}

static inline bool cpu_is_initialised(percpu_t* cpu) {
    return __atomic_load_n(&cpu->flags, __ATOMIC_ACQUIRE) & CPU_INITIALISED;
}

static inline bool cpu_is_online(percpu_t* cpu) {
    return cpumask_test_cpu(cpu->cpu_id, &cpu_online_mask);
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