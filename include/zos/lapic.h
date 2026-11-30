/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef LAPIC_GENERIC_H
#define LAPIC_GENERIC_H

#include <stdint.h>
#include <stdbool.h>

bool lapic_init(void);
void lapic_local_init(void);
uint32_t lapic_get_id(void);
void lapic_eoi(void);
void lapic_timer_calibrate(void);
void lapic_timer_start(uint32_t hz);

#endif