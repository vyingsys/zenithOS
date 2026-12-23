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
#include "gdt.h"
#include "tss.h"
#include "pic.h"
#include "idt.h"

static gdt_table_t gdt_bsp;
static tss_t tss_bsp;
static __attribute__((aligned(16))) uint8_t ist_bsp[IST_STACK_SIZE * 4];

static void cpu_setup(percpu_t* cpu) {
    gdt_init_table(cpu);
    gdt_load(cpu);
    cpuid_setup();
    msr_init(cpu);
    idt_load();
    __atomic_fetch_or(&cpu->flags, CPU_INITIALISED, __ATOMIC_RELEASE);
}

void interrupts_init(percpu_t* cpu) {
    if(__atomic_load_n(&cpu->flags, __ATOMIC_ACQUIRE) & CPU_INITIALISED) return;
    cpu->gdt = &gdt_bsp;
    cpu->tss = &tss_bsp;
    tss_set_ist(cpu->tss, ist_bsp);
    idt_init();
    pic_init();
    cpu_setup(cpu);
}

int interrupts_prepare_ap(percpu_t *cpu) {
    void* ist = buddy_alloc(3, ZONE_NORMAL);
    if(ist == NULL) return -ENOMEM;
    void* gdt_addr = buddy_alloc(0, ZONE_NORMAL);
    if(gdt_addr == NULL) {
        buddy_free(ist, 3);
        return -ENOMEM;
    }
    memset(gdt_addr, 0, PAGE_SIZE);
    gdt_table_t* gdt = (gdt_table_t*)gdt_addr;
    tss_t* tss = (tss_t*)((uint64_t)gdt_addr + sizeof(gdt_table_t));
    cpu->gdt = gdt;
    cpu->tss = tss;
    tss_set_ist(tss, ist);
    return 0;
}

void interrupts_init_ap(percpu_t* cpu) {
    if(__atomic_load_n(&cpu->flags, __ATOMIC_ACQUIRE) & CPU_INITIALISED) return;
    cpu_setup(cpu);
}
