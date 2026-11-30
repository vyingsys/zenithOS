// SPDX-License-Identifier: GPL-2.0-only
#include "msr.h"
#include <zos/x64/percpu.h>
#include <zos/paging/pat.h>
#include <zos/fb.h>
#include <stdint.h>
#include <stddef.h>

extern void syscall_entry(void);

void msr_init(percpu_t* cpu) {
    wrmsr(MSR_IA32_GS_BASE, (uint64_t)cpu);
    wrmsr(MSR_IA32_KERNEL_GS_BASE, 0);

    uint64_t star = (0x1BULL << 48) | (0x08ULL << 32);
    wrmsr(MSR_IA32_STAR, star);

    wrmsr(MSR_IA32_LSTAR, (uint64_t)syscall_entry);

    wrmsr(MSR_IA32_FMASK, 0x200);

    uint64_t efer = rdmsr(MSR_IA32_EFER);
    efer |= (1 << 0) | (1 << 11);
    wrmsr(MSR_IA32_EFER, efer);

    wrmsr(MSR_IA32_TSC_AUX, cpu->cpu_id);

    uint64_t pat = compute_pat();
    wrmsr(MSR_IA32_PAT, pat);
    printf("\n@i[MSR]: Wrote %x on MSR 0x277", rdmsr(MSR_IA32_PAT));
}