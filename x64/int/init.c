/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <zos/x64/percpu.h>
#include <zos/fb.h>
#include <zos/int.h>
#include <x64/sys/msr.h>
#include <zos/x64/cpuid.h>
#include <zos/compile/limits.h>
#include <zos/mm/buddy.h>
#include <zos/string.h>
#include <zos/sys/error.h>
#include <zos/paging/stack.h>
#include <zos/irq.h>
#include "gdt.h"
#include "tss.h"
#include "pic.h"
#include "idt.h"

static gdt_table_t gdt_bsp;
static tss_t tss_bsp;
static __attribute__((aligned(16))) uint8_t ist_bsp[IST_STACK_SIZE * 4];
static irq_desc_list_t irq_bsp;

static void cpu_setup(percpu_t* cpu) {
    gdt_init_table(cpu);
    gdt_load(cpu);
    wrmsr(MSR_IA32_GS_BASE, (uint64_t)cpu);
    wrmsr(MSR_IA32_KERNEL_GS_BASE, 0);
    cpuid_setup();
    msr_init();
    idt_load();
    cpu_set_initialised(cpu);
}

void interrupts_init(percpu_t* cpu) {
    if(cpu_is_initialised(cpu)) return;
    cpu->gdt = &gdt_bsp;
    cpu->tss = &tss_bsp;
    cpu->irq_list = &irq_bsp;
    tss_set_ist(cpu->tss, ist_bsp);
    idt_init();
    pic_init();
    cpu_setup(cpu);
}

#define IST_COUNT 4
#define IST_ORDER 1
_Static_assert((PAGE_SIZE << IST_ORDER) == IST_STACK_SIZE, "IST order mismatch");

int interrupts_prepare_ap(percpu_t *cpu) {
    void* gdt_addr = buddy_alloc(0, ZONE_NORMAL);
    if(gdt_addr == NULL) {
        return -ENOMEM;
    }
    uint8_t irq_order = get_order(sizeof(irq_desc_list_t));
    void* irq_addr = buddy_alloc(irq_order, ZONE_NORMAL);
    if(irq_addr == NULL) {
        buddy_free(gdt_addr, 0);
        return -ENOMEM;
    }
    memset(gdt_addr, 0, PAGE_SIZE);
    memset(irq_addr, 0, sizeof(irq_desc_list_t));
    gdt_table_t* gdt = (gdt_table_t*)gdt_addr;
    tss_t* tss = (tss_t*)((uint64_t)gdt_addr + sizeof(gdt_table_t));
    for(int i = 0; i < IST_COUNT; i++) {
        void* top = stack_alloc(IST_ORDER);
        if(top == NULL) {
            while(--i >= 0) stack_free((void*)tss->ist[i]);
            buddy_free(gdt_addr, 0);
            buddy_free(irq_addr, irq_order);
            return -ENOMEM;
        }
        tss->ist[i] = (uint64_t)top;
    }
    cpu->gdt = gdt;
    cpu->tss = tss;
    cpu->irq_list = irq_addr;
    return 0;
}

void interrupts_init_ap(percpu_t* cpu) {
    if(cpu_is_initialised(cpu)) return;
    cpu_setup(cpu);
}
