/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef X64_CPUID_H
#define X64_CPUID_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    uint32_t eax, ebx, ecx, edx;
} cpuid_regs_t;

typedef enum {
    CPU_VENDOR_UNKNOWN,
    CPU_VENDOR_INTEL,
    CPU_VENDOR_AMD
} cpu_vendor_t;

typedef struct {
    bool fsgsbase, smep, smap, pcid, xapic, x2apic, nx, xsave, avx;
    bool rdtscp, rdpid, pat, pge, umip, invpcid, pku, arch_capabilities;
    bool core_capabilities, hypervisor, invariant_tsc, tsc_adjust;
    cpu_vendor_t vendor;
} cpu_features_t;

void cpuid_count(uint32_t leaf, uint32_t subleaf, cpuid_regs_t* out);
void cpuid_setup(void);
uint32_t cpuid_max_leaf(void);
uint32_t cpuid_max_ext_leaf(void);
bool cpuid_has_leaf(uint32_t leaf);
const cpu_features_t* cpu_features(void);

#endif