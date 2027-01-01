/* SPDX-License-Identifier: GPL-2.0-only */
#include <zos/tsc.h>
#include <stdint.h>
#include <zos/hpet.h>
#include <zos/panic.h>
#include <zos/x64/cpuid.h>

static uint8_t g_tsc_calibrated = 0;
static uint64_t g_tsc_per_us = 0;

uint64_t rdtsc(void) {
    __asm__ volatile("lfence" ::: "memory");
    uint64_t tsc = __builtin_ia32_rdtsc();
    __asm__ volatile("lfence" ::: "memory");
    return tsc;
}

void calibrate_tsc(void) {
    const cpu_features_t* features = cpu_features();
    if(!features->invariant_tsc) panic("cpu: cpu does not have Invariant TSC");
    uint64_t old_tsc = rdtsc();
    hpet_wait_ms(10U);
    uint64_t new_tsc = rdtsc();
    g_tsc_per_us = (new_tsc - old_tsc) / (10U * 1000U);
    g_tsc_calibrated = 1;
}

uint64_t timeout_us(uint64_t us) {
    if(g_tsc_calibrated == 0) panic("tsc: tsc not calibrated");
    return rdtsc() + (g_tsc_per_us * (uint64_t)us);
}

uint64_t timeout_ms(uint64_t ms) {
    if(g_tsc_calibrated == 0) panic("tsc: tsc not calibrated");
    return (timeout_us(ms * 1000));
}
