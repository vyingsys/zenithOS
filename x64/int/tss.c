/* SPDX-License-Identifier: GPL-2.0-only */
#include <zos/compile/limits.h>
#include <zos/x64/percpu.h>
#include <zos/x64/segments.h>
#include "tss.h"
#include "gdt.h"

extern void ltr(uint16_t selector);

#define IST_STACK_SIZE 8192
static tss_t percpu_tss[MAX_SUPPORTED_CPUS];
static uint8_t ist_df_stack[MAX_SUPPORTED_CPUS][IST_STACK_SIZE] __attribute__((aligned(16)));
static uint8_t ist_nmi_stack[MAX_SUPPORTED_CPUS][IST_STACK_SIZE] __attribute__((aligned(16)));
static uint8_t ist_db_stack[MAX_SUPPORTED_CPUS][IST_STACK_SIZE] __attribute__((aligned(16)));
static uint8_t ist_mc_stack[MAX_SUPPORTED_CPUS][IST_STACK_SIZE] __attribute__((aligned(16)));

void tss_init(percpu_t* cpu, TSSDesc_t* desc) {
    cpu->tss = &percpu_tss[cpu->cpu_id];
    cpu->tss->rsp0 = cpu->kernel_rsp;
    cpu->tss->ist[0] = (uint64_t)&ist_df_stack[cpu->cpu_id][IST_STACK_SIZE];
    cpu->tss->ist[1] = (uint64_t)&ist_nmi_stack[cpu->cpu_id][IST_STACK_SIZE];
    cpu->tss->ist[2] = (uint64_t)&ist_db_stack[cpu->cpu_id][IST_STACK_SIZE];
    cpu->tss->ist[3] = (uint64_t)&ist_mc_stack[cpu->cpu_id][IST_STACK_SIZE];
    cpu->tss->iopb = sizeof(tss_t);
    uint64_t base  = (uint64_t)cpu->tss;
    uint32_t limit = sizeof(tss_t) - 1;

    uint16_t selector = TSS_SEL;
    desc->limit_lo   = limit & 0xFFFF;
    desc->base_lo    = base  & 0xFFFF;
    desc->base_mid   = (base  >> 16) & 0xFF;
    desc->access = TSS_TYPE_AVAIL_64 | (GDT_ACCESS_RING0 << 5) | (GDT_ACCESS_PRESENT << 7);
    desc->limit_hi   = (limit >> 16) & 0xF;
    desc->base_hi    = (base  >> 24) & 0xFF;
    desc->base_upper = (base  >> 32) & 0xFFFFFFFF;
    desc->reserved   = 0;

    ltr(selector);
}
