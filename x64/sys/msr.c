// SPDX-License-Identifier: GPL-2.0-only
#include "msr.h"
#include <zos/x64/percpu.h>
#include <zos/paging/pat.h>
#include <zos/x64/segments.h>
#include <zos/fb.h>
#include <stdint.h>
#include <stddef.h>

extern void syscall_entry(void);

void msr_init(percpu_t* cpu) {
    wrmsr(MSR_IA32_GS_BASE, (uint64_t)cpu);
    wrmsr(MSR_IA32_KERNEL_GS_BASE, 0);

    /* SYSRET base with RPL=3 baked in: some AMD CPUs do not OR it into the
     * selectors that sysretq loads.
     * CS = base + 16 = 0x2B. KERNEL_CS keeps RPL 0. */
    uint64_t star = ((SYSRET_BASE | 3ULL) << 48) | (KERNEL_CS << 32);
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