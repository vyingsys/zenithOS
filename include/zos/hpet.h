/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef HWCLK_HPET_H
#define HWCLK_HPET_H

#include <stdint.h>

bool hpet_available(void);
void hpet_wait_us(uint64_t us);
void hpet_wait_ms(uint64_t ms);
int hpet_init(void);

#endif