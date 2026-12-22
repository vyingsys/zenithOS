/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <stdbool.h>
#include <zos/x64/percpu.h>
#include <zos/fb.h>
#include <zos/panic.h>
#include <zos/lapic.h>
#include <zos/x64/smp.h>

static int32_t owner = -1;

void panic_begin(void) {
    __asm__ volatile("cli");
    int32_t me = (int32_t)get_percpu()->cpu_id;
    int32_t expected = -1;
    if(!__atomic_compare_exchange_n(&owner, &expected, me, false, __ATOMIC_RELEASE, __ATOMIC_RELAXED)) {
        if(expected == me) {
            fb_break_lock();
            printf("\n@a[PANIC]: Nested panic by core %u", me);
        }
        while(1) __asm__ volatile("cli; hlt");
    }
    for(size_t i = 0; i < nr_cpu_ids; i++) {
        if((int32_t)i == me) continue;
        percpu_t* cpu = smp_get_percpu(i);
        if(cpu == NULL) continue;
        size_t flags = __atomic_load_n(&cpu->flags, __ATOMIC_ACQUIRE);
        if(flags & CPU_INITIALISED) lapic_send_ipi(IPI_TARGET_ONE, cpu->apic_id, IPI_MODE_NMI, 0);
    }
    fb_break_lock();
    return;
}

void __attribute__((noreturn)) panic_end(const char* msg) {
    printf("\n@f[PANIC]: KERNEL PANIC");
    printf("\n@f Error: %s", msg);
    percpu_t* self = get_percpu();
    printf("\n@f Core: %u", self->cpu_id);
    while(1) __asm__ volatile("cli; hlt");
}

void __attribute__((noreturn)) panic(const char* msg) {
    panic_begin();
    panic_end(msg);
}
