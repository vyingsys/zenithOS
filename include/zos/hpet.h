/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef HWCLK_HPET_H
#define HWCLK_HPET_H

bool hpet_init(void);
void hpet_wait_us(uint64_t us);

#endif