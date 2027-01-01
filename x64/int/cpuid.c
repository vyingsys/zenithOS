/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <stdbool.h>
#include <zos/x64/cpuid.h>
#include <zos/panic.h>
#include <zos/string.h>
#include <zos/fb.h>

static bool initialised = false;

void cpuid_count(uint32_t leaf, uint32_t subleaf, cpuid_regs_t* out) {
    __asm__ volatile("cpuid"
        : "=a"(out->eax), "=b"(out->ebx), "=c"(out->ecx), "=d"(out->edx)
        : "0"(leaf), "2"(subleaf));
}

static uint32_t max_leaf = 0;
static uint32_t max_ext_leaf = 0;
static cpu_features_t features = {};

static void cpu_feature_leaf_1(void) {
    cpuid_regs_t out = {};
    if(cpuid_has_leaf(1)) {
        cpuid_count(1, 0, &out);
        if(out.ecx & (1ULL << 31)) features.hypervisor = true;
        if(out.ecx & (1ULL << 17)) features.pcid = true;
        if(out.ecx & (1ULL << 21)) features.x2apic = true;
        if(out.ecx & (1ULL << 26)) features.xsave = true;
        if(out.ecx & (1ULL << 28)) features.avx = true;
        if(out.edx & (1ULL << 9)) features.xapic = true;
        if(out.edx & (1ULL << 13)) features.pge = true;
        if(out.edx & (1ULL << 16)) features.pat = true;
    }
}

static void cpu_feature_leaf_7(void) {
    cpuid_regs_t out = {};
    if(cpuid_has_leaf(7)) {
        cpuid_count(7, 0, &out);
        if(out.ebx & 1) features.fsgsbase = true;
        if(out.ebx & (1ULL << 7)) features.smep = true;
        if(out.ebx & (1ULL << 10)) features.invpcid = true;
        if(out.ebx & (1ULL << 20)) features.smap = true;
        if(out.ecx & (1ULL << 2)) features.umip = true;
        if(out.ecx & (1ULL << 3)) features.pku = true;
        if(out.ecx & (1ULL << 22)) features.rdpid = true;
        if(out.edx & (1ULL << 29)) features.arch_capabilities = true;
        if(out.edx & (1ULL << 30)) features.core_capabilities = true;
    }
}

static void cpu_feature_ext_1(void) {
    cpuid_regs_t out = {};
    if(cpuid_has_leaf(0x80000001)) {
        cpuid_count(0x80000001, 0, &out);
        if(out.edx & (1ULL << 20)) features.nx = true;
        if(out.edx & (1ULL << 27)) features.rdtscp = true;
    }
}

static void cpu_feature_ext_7(void) {
    cpuid_regs_t out = {};
    if(cpuid_has_leaf(0x80000007)) {
        cpuid_count(0x80000007, 0, &out);
        if(out.edx  & (1ULL << 8)) features.invariant_tsc = true;
    }
}

static void cpu_features_init(void) {
    char vendor[13];
    cpuid_regs_t out = {};
    cpuid_count(0, 0, &out);
    memcpy(&vendor[0], &out.ebx, 4);
    memcpy(&vendor[4], &out.edx, 4);
    memcpy(&vendor[8], &out.ecx, 4);
    vendor[12] = '\0';
    printf("\n@s[CPUID]: Vendor: %s", vendor);
    if(strcmp(vendor, "GenuineIntel") == 0) {
        features.vendor = CPU_VENDOR_INTEL;
    } else if(strcmp(vendor, "AuthenticAMD") == 0) {
        features.vendor = CPU_VENDOR_AMD;
    } else features.vendor = CPU_VENDOR_UNKNOWN;
    cpu_feature_leaf_1();
    cpu_feature_leaf_7();
    cpu_feature_ext_1();
    cpu_feature_ext_7();
}

void cpuid_setup(void) {
    if(initialised) return;
    cpuid_regs_t out = {};
    cpuid_count(0, 0, &out);
    max_leaf = out.eax;
    cpuid_count(0x80000000, 0, &out);
    if((out.eax & 0xFFFF0000) == 0x80000000) {
        max_ext_leaf = out.eax;
    } else {
        max_ext_leaf = 0;
    }
    initialised = true;
    cpu_features_init();
}

uint32_t cpuid_max_leaf(void) {
    if(!initialised) panic("cpuid: not yet initialised");
    return max_leaf;
}

uint32_t cpuid_max_ext_leaf(void) {
    if(!initialised) panic("cpuid: not yet initialised");
    return max_ext_leaf;
}

bool cpuid_has_leaf(uint32_t leaf) {
    if(!initialised) panic("cpuid: not yet initialised");
    if(leaf & 0x80000000) {
        if(leaf > cpuid_max_ext_leaf()) {
            return false;
        }
    } else {
        if(leaf > cpuid_max_leaf()) {
            return false;
        }
    }
    return true;
}

const cpu_features_t* cpu_features(void) {
    return (const cpu_features_t*)&features;
}
