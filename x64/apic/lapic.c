/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <cpuid.h>
#include <x64/sys/msr.h>
#include <zos/fb.h>
#include <zos/lapic.h>
#include <zos/paging/mmio.h>

#define CPUID1_EDX_APIC (1U << 9)
#define CPUID1_ECX_X2APIC (1U << 21)
#define APIC_BASE_X2APIC (1ULL << 10)
#define APIC_BASE_ADDR_MASK 0x000FFFFFFFFFF000ULL

typedef enum { LAPIC_XAPIC, LAPIC_X2APIC } lapic_mode_t;
static lapic_mode_t lapic_mode;
static volatile uint32_t* lapic_base;

bool lapic_init(void) {
    uint32_t eax, ebx, ecx, edx;
    __get_cpuid(1, &eax, &ebx, &ecx, &edx);

    if(!(edx & CPUID1_EDX_APIC)) return false;
    bool x2apic_cap = ecx & CPUID1_ECX_X2APIC;
    uint64_t apic_base = rdmsr(MSR_IA32_APIC_BASE);
    if(x2apic_cap || (apic_base & APIC_BASE_X2APIC)) {
        lapic_mode = LAPIC_X2APIC;
    } else {
        lapic_mode = LAPIC_XAPIC;
    }
    if(lapic_mode == LAPIC_XAPIC) {
        uint64_t phys = apic_base & APIC_BASE_ADDR_MASK;
        lapic_base = ioremap(phys, 0x1000);
        if(lapic_base == NULL) return false;
    }
    printf("\n@s[LAPIC]: Chose %s Mode", (lapic_mode == LAPIC_XAPIC) ? "xAPIC" : "x2APIC");
    return true;
}

#define APIC_BASE_ENABLE (1ULL << 11)

void lapic_local_init(void) {
    uint64_t apic_base = rdmsr(MSR_IA32_APIC_BASE);
    apic_base |= APIC_BASE_ENABLE;
    wrmsr(MSR_IA32_APIC_BASE, apic_base);
    if(lapic_mode == LAPIC_X2APIC) {
        apic_base |= APIC_BASE_X2APIC;
        wrmsr(MSR_IA32_APIC_BASE, apic_base);
    }
    apic_base = rdmsr(MSR_IA32_APIC_BASE);
}

#define LAPIC_REG_ID        0x020
#define LAPIC_REG_VERSION   0x030
#define X2APIC_MSR_BASE     0x800

static uint32_t lapic_read(uint32_t reg) {
    if(lapic_mode == LAPIC_XAPIC) {
        return lapic_base[reg / 4];
    } else return rdmsr(0x800 + (reg >> 4));
}

static void lapic_write(uint32_t reg, uint32_t val) {
    if(lapic_mode == LAPIC_XAPIC) {
        lapic_base[reg / 4] = val;
    } else wrmsr(0x800 + (reg >> 4), val);
}

uint32_t lapic_get_id(void) {
    if(lapic_mode == LAPIC_XAPIC) {
        return lapic_read(LAPIC_REG_ID) >> 24; 
    } else return lapic_read(LAPIC_REG_ID);
}