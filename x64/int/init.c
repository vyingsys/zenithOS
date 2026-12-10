/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <zos/x64/percpu.h>
#include <zos/fb.h>
#include <zos/int.h>
#include <x64/sys/msr.h>
#include <zos/x64/cpuid.h>
#include "gdt.h"
#include "pic.h"
#include "idt.h"

static void cpu_setup(percpu_t* cpu) {
    gdt_init_table(cpu->cpu_id);
    gdt_load(cpu);
    cpuid_setup();
    msr_init(cpu);
    idt_load();
    __atomic_fetch_or(&cpu->flags, CPU_INITIALISED, __ATOMIC_RELEASE);
    printf("\n@s[INT]@t: Setup on core %d", cpu->cpu_id);
}

void interrupts_init(percpu_t* cpu) {
    if(__atomic_load_n(&cpu->flags, __ATOMIC_ACQUIRE) & CPU_INITIALISED) return;
    idt_init();
    pic_init();
    cpu_setup(cpu);
}

void interrupts_init_ap(percpu_t* cpu) {
    if(__atomic_load_n(&cpu->flags, __ATOMIC_ACQUIRE) & CPU_INITIALISED) return;
    cpu_setup(cpu);
}