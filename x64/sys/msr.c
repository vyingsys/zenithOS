// SPDX-License-Identifier: GPL-2.0-only
#include "msr.h"
#include <zos/x64/percpu.h>
#include <zos/paging/pat.h>
#include <zos/x64/segments.h>
#include <zos/x64/cpuid.h>
#include <zos/panic.h>
#include <zos/fb.h>
#include <stdint.h>
#include <stddef.h>

extern void syscall_entry(void);

#define EFER_SCE (1ULL << 0)
#define EFER_NXE (1ULL << 11)

void cpu_efer_init(void) {
    const cpu_features_t* features = cpu_features();
    if(!features->nx) {
        printf("\n@a[KRNL]: CPU does not support NXE, can not continue boot");
        panic("cpu: missing cpu capability");
    }
    uint64_t efer = rdmsr(MSR_IA32_EFER);
    efer |= EFER_SCE | EFER_NXE;
    wrmsr(MSR_IA32_EFER, efer);
}

#define RFLAGS_TF (1ULL << 8)
#define RFLAGS_IF (1ULL << 9)
#define RFLAGS_DF (1ULL << 10)
#define RFLAGS_NT (1ULL << 14)
#define RFLAGS_AC (1ULL << 18)
#define SYSCALL_FMASK (RFLAGS_TF | RFLAGS_IF | RFLAGS_DF | RFLAGS_NT | RFLAGS_AC)

void cpu_syscall_init(percpu_t* cpu) {
    wrmsr(MSR_IA32_GS_BASE, (uint64_t)cpu);
    wrmsr(MSR_IA32_KERNEL_GS_BASE, 0);
    uint64_t star = ((SYSRET_BASE | 3ULL) << 48) | (KERNEL_CS << 32);
    wrmsr(MSR_IA32_STAR, star);
    wrmsr(MSR_IA32_LSTAR, (uint64_t)syscall_entry);
    wrmsr(MSR_IA32_FMASK, SYSCALL_FMASK);
    const cpu_features_t* features = cpu_features();
    if(features->rdtscp || features->rdpid) {
        wrmsr(MSR_IA32_TSC_AUX, cpu->cpu_id);
    }
    
}

void cpu_pat_init(void) {
    const cpu_features_t* features = cpu_features();
    if(features->pat) {
        uint64_t pat = compute_pat();
        wrmsr(MSR_IA32_PAT, pat);
    } else {
        printf("\n@f[CPU]: CPU does not have PAT capability");
    }
}

void msr_init(percpu_t* cpu) {
    cpu_efer_init();
    cpu_pat_init();
    cpu_syscall_init(cpu);
}