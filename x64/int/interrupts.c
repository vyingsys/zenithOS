/* SPDX-License-Identifier: GPL-2.0-only */
#include <stddef.h>
#include <zos/irq.h>
#include <zos/int.h>
#include <zos/panic.h>
#include "gdt.h"
#include <x64/sys/msr.h>
#include "idt.h"
#include "frame.h"
#include "pic.h"
#include <zos/fb.h>
#include <zos/x64/percpu.h>

static irq_handler_t irq_table[224];

typedef enum {
    CPU_INITIALISED = 0x1
} cpu_flags_e;

void interrupts_init(percpu_t* cpu) {
    if(cpu->flags & CPU_INITIALISED) return;
    gdt_init_table(cpu->cpu_id);
    gdt_load(cpu);
    msr_init(cpu);
    idt_init();
    idt_load();
    pic_init();
    cpu->flags = CPU_INITIALISED;
    printf("\n@s[INT]@t: Setup on core %d", cpu->cpu_id);
}

void interrupts_init_ap(percpu_t* cpu) {
    if(cpu->flags & CPU_INITIALISED) return;
    gdt_init_table(cpu->cpu_id);
    gdt_load(cpu);
    msr_init(cpu);
    idt_load();
    cpu->flags = CPU_INITIALISED;
    printf("\n@s[INT]@t: Setup on core %d", cpu->cpu_id);
}

/* IRQ Dispatcher */
void irq_install_handler(uint8_t vector, irq_handler_t handler) {
    if(vector < 32) {
        printf("\n@f[IRQ - FATAL]: irq_install_handler CALLED WITH VECTOR WITHIN CPU EXCEPTION RANGE, ABORTING.");
        return;
    }
    if(handler == NULL) {
        printf("\n@w[IRQ - WARN]: Handler is NULL");
    }
    irq_table[vector - 32] = handler;
}

void irq_handler(interrupt_frame *frame) {
    panic("RECEIVED IRQ WHILE SYSTEM IS UNSTABLE - CAN NOT SEND EOI");
    if(frame->int_no < 32) {
        panic("RECEIVED EXCEPTION AS IRQ");
    }
    uint8_t vector = frame->int_no - 32;
    if(irq_table[vector] == NULL) {
        printf("\n@w[IRQ - WARN]: Handler is NULL, VEC: %x", frame->int_no - 32);
        // lapic_eoi();
        return;
    }
    irq_table[vector](frame);
    // lapic_eoi();
}