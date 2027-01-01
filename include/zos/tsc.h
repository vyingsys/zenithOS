/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef TSC_UTILS_H
#define TSC_UTILS_H

#include <stdint.h>

void calibrate_tsc(void);
uint64_t rdtsc(void);
uint64_t timeout_us(uint64_t us);
uint64_t timeout_ms(uint64_t ms);
void tsc_sync_check(void);

#endif