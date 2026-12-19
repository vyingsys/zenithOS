/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include "idt.h"
#include "gdt.h"
#include "isr.h"

static idt_entry_t idt_entry[256];
static void idt_add_entry(int vector, void *handler, uint16_t selector, uint8_t ist, type_attr_t attr) {
    idt_entry[vector].hdlr_low = (uint64_t)handler & 0xFFFF;
    idt_entry[vector].hdlr_mid = ((uint64_t)handler >> 16) & 0xFFFF;
    idt_entry[vector].hdlr_hi  = (uint64_t)handler >> 32;
    
    idt_entry[vector].ist = ist;
    idt_entry[vector].selector = selector;
    idt_entry[vector].type_attr = attr;
    idt_entry[vector].reserved = 0;
}

void idt_init(void) {
    type_attr_t attr;
    attr.gate = ATTR_GATE_INT;
    attr.storage = 0;
    attr.dpl =  ATTR_DPL_KRNL;
    attr.present = ATTR_PRESENT;

    type_attr_t attr_user = attr;
    attr_user.dpl = ATTR_DPL_USER;
    void* isr[32] = {
        isr0,
        isr1,
        isr2,
        isr3,
        isr4,
        isr5,
        isr6,
        isr7,
        isr8,
        isr9,
        isr10,
        isr11,
        isr12,
        isr13,
        isr14,
        isr15,
        isr16,
        isr17,
        isr18,
        isr19,
        isr20,
        isr21,
        isr22,
        isr23,
        isr24,
        isr25,
        isr26,
        isr27,
        isr28,
        isr29,
        isr30,
        isr31,
    };

    for(uint8_t i = 0; i < 32; i++) {
        idt_add_entry(i, (void*)isr[i], IDT_KRNL_BYTE, 0, (i == 3) ? attr_user : attr);
    }
    
    idt_add_entry(18, (void*)isr[18], IDT_KRNL_BYTE, 4, attr);
    idt_add_entry(1, (void*)isr[1], IDT_KRNL_BYTE, 3, attr);
    idt_add_entry(2, (void*)isr[2], IDT_KRNL_BYTE, 2, attr);
    idt_add_entry(8, (void*)isr[8], IDT_KRNL_BYTE, 1, attr);

    for(int vector = 32; vector < 256; vector++) {
        idt_add_entry(vector, irq_stub_table[vector - 32], IDT_KRNL_BYTE, 0, attr);
    }
}

void idt_load(void) {
    IDTDesc_t idtr;
    idtr.base = (uint64_t)idt_entry;
    idtr.limit = (uint16_t)(sizeof(idt_entry) - 1);

    lidt(&idtr);
}
