/* SPDX-License-Identifier: GPL-2.0-only */
#include "msr.h"
#include <zos/x64/msr.h>
#include <zos/x64/percpu.h>
#include <zos/paging/pat.h>
#include <zos/x64/segments.h>
#include <zos/x64/cpuid.h>
#include <zos/panic.h>
#include <zos/fb.h>
#include <zos/x64/cr4.h>
#include <zos/x64/cr0.h>
#include <stdint.h>
#include <stddef.h>

void cpu_cr0_init(void) {
    uint64_t cr0;
    __asm__ volatile("mov %%cr0, %0" : "=r"(cr0));
    cr0 |= CR0_MP | CR0_NE | CR0_WP;
    cr0 &= ~(CR0_EM | CR0_TS | CR0_NW | CR0_CD);
    __asm__ volatile("mov %0, %%cr0" :: "r"(cr0) : "memory");
}

void cpu_cr4_init(void) {
    uint64_t cr4;
    __asm__ volatile("mov %%cr4, %0" : "=r"(cr4));
    const cpu_features_t* features = cpu_features();
    if(features->pge) cr4 |= CR4_PGE;
    if(features->umip) cr4 |= CR4_UMIP;
    if(features->smep) cr4 |= CR4_SMEP;
    if(features->smap) cr4 |= CR4_SMAP;
    if(features->fsgsbase) cr4 |= CR4_FSGSBASE;
    cr4 |= CR4_DE | CR4_OSFXSR | CR4_OSXMMEXCPT | CR4_MCE;
    __asm__ volatile("mov %0, %%cr4" :: "r"(cr4) : "memory");
}

void cpu_fpu_init(void) {
    const cpu_features_t* features = cpu_features();
    if (features->xsave) {
        uint64_t cr4;
        __asm__ volatile("mov %%cr4, %0" : "=r"(cr4));
        cr4 |= CR4_OSXSAVE;
        __asm__ volatile("mov %0, %%cr4" :: "r"(cr4));
        uint32_t xcr0 = features->avx ? 0x7 : 0x3;
        __asm__ volatile("xsetbv" :: "c"(0), "a"(xcr0), "d"(0));
    }
    __asm__ volatile("fninit");
    uint32_t mxcsr = 0x1F80;
    __asm__ volatile("ldmxcsr %0" :: "m"(mxcsr));
}

#define EFER_SCE (1ULL << 0)
#define EFER_NXE (1ULL << 11)

void cpu_efer_init(void) {
    const cpu_features_t* features = cpu_features();
    if(!features->nx) {
        printf("\n@a[KRNL]: CPU does not support NXE, can not continue boot");
        panic("cpu: missing cpu capability");
    }
    uint64_t efer = rdmsr(MSR_IA32_EFER);
    efer |= EFER_NXE;
    wrmsr(MSR_IA32_EFER, efer);
}

void cpu_syscall_init(percpu_t* cpu) {
    wrmsr(MSR_IA32_GS_BASE, (uint64_t)cpu);
    wrmsr(MSR_IA32_KERNEL_GS_BASE, 0);
}

void cpu_pat_init(void) {
    const cpu_features_t* features = cpu_features();
    if(features->pat) {
        uint64_t pat = compute_pat();
        wrmsr(MSR_IA32_PAT, pat);
    } else {
        printf("\n@f[KRNL]: CPU does not have PAT capability");
        panic("cpu: missing cpu capability");
    }
}

void msr_init(percpu_t* cpu) {
    cpu_cr0_init();
    cpu_cr4_init();
    cpu_fpu_init();
    cpu_efer_init();
    cpu_pat_init();
    cpu_syscall_init(cpu);
}
