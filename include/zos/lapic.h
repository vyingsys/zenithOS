/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef LAPIC_GENERIC_H
#define LAPIC_GENERIC_H

#include <stdint.h>
#include <stdbool.h>

void lapic_local_init(void);
void lapic_timer_local_start(uint32_t hz);
uint32_t lapic_get_id(void);
void lapic_eoi(void);
void sleep_ms(uint32_t ms);

typedef enum {
    IPI_MODE_FIXED,
    IPI_MODE_NMI,
    IPI_MODE_INIT,
    IPI_MODE_STARTUP,
} ipi_mode_t;

typedef enum {
    IPI_TARGET_ONE,
    IPI_TARGET_ALL_BUT_SELF
} ipi_target_t;

int lapic_send_ipi(ipi_target_t target, uint32_t apic_id, ipi_mode_t mode, uint8_t vector);

#endif