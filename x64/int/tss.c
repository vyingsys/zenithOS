/* SPDX-License-Identifier: GPL-2.0-only */
#include <zos/compile/limits.h>
#include <zos/x64/percpu.h>
#include <zos/x64/segments.h>
#include "tss.h"
#include "gdt.h"

extern void ltr(uint16_t selector);

void tss_init(percpu_t* cpu, TSSDesc_t* desc) {
    cpu->tss->rsp0 = cpu->kernel_rsp;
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

void tss_set_ist(tss_t* tss, void* base) {
    uint64_t top_df = (uint64_t)base + IST_STACK_SIZE;
    tss->ist[0] = top_df;
    uint64_t top_nmi = (uint64_t)base + (IST_STACK_SIZE * 2);
    tss->ist[1] = top_nmi;
    uint64_t top_db = (uint64_t)base + (IST_STACK_SIZE * 3);
    tss->ist[2] = top_db;
    uint64_t top_mc = (uint64_t)base + (IST_STACK_SIZE * 4);
    tss->ist[3] = top_mc;
}
