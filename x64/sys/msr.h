/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef MSR_H
#define MSR_H

#include <stdint.h>
#include <zos/x64/msr.h>

#define MSR_IA32_PAT            0x277
#define MSR_IA32_EFER           0xC0000080
#define MSR_IA32_STAR           0xC0000081
#define MSR_IA32_LSTAR          0xC0000082
#define MSR_IA32_FMASK          0xC0000084
#define MSR_IA32_GS_BASE        0xC0000101
#define MSR_IA32_KERNEL_GS_BASE 0xC0000102
#define MSR_IA32_TSC_AUX        0xC0000103
#define MSR_IA32_APIC_BASE      0x1B

struct percpu_t;
void msr_init(struct percpu_t* cpu);

#endif