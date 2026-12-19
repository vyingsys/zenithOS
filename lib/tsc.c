/* SPDX-License-Identifier: GPL-2.0-only */
#include <zos/tsc.h>
#include <stdint.h>
#include <zos/lapic.h>

static uint8_t g_tsc_calibrated = 0;
static uint64_t g_tsc_per_us = 0;

uint64_t rdtsc(void) {
    __asm__ volatile("lfence" ::: "memory");
    uint64_t tsc = __builtin_ia32_rdtsc();
    __asm__ volatile("lfence" ::: "memory");
    return tsc;
}

static void calibrate_tsc(void) {
    uint64_t old_tsc = rdtsc();
    sleep_ms(10U);
    uint64_t new_tsc = rdtsc();
    g_tsc_per_us = (new_tsc - old_tsc) / (10U * 1000U);
    g_tsc_calibrated = 1;
}

uint64_t timeout_us(uint32_t us) {
    if(g_tsc_calibrated == 0) calibrate_tsc();
    return __builtin_ia32_rdtsc() + (g_tsc_per_us * (uint64_t)us);
}

uint64_t timeout_ms(uint32_t ms) {
    if(g_tsc_calibrated == 0) calibrate_tsc();
    return (timeout_us(ms * 1000));
}
