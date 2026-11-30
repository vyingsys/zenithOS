/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <zos/x64/percpu.h>
#include <zos/fb.h>
#include <zos/int.h>
#include <x64/sys/msr.h>
#include "gdt.h"
#include "pic.h"
#include "idt.h"

typedef enum {
    CPU_INITIALISED = 0x1
} cpu_flags_e;

static void cpu_setup(percpu_t* cpu) {
    gdt_init_table(cpu->cpu_id);
    gdt_load(cpu);
    msr_init(cpu);
    idt_load();
    cpu->flags |= CPU_INITIALISED;
    printf("\n@s[INT]@t: Setup on core %d", cpu->cpu_id);
}

void interrupts_init(percpu_t* cpu) {
    if(cpu->flags & CPU_INITIALISED) return;
    idt_init();
    pic_init();
    cpu_setup(cpu);
}

void interrupts_init_ap(percpu_t* cpu) {
    if(cpu->flags & CPU_INITIALISED) return;
    cpu_setup(cpu);
}