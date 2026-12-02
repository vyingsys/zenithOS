/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef IOAPIC_GENERIC_H
#define IOAPIC_GENERIC_H

#include <stdint.h>
#include <stdbool.h>

bool ioapic_init(void);
int ioapic_mask_gsi(uint32_t gsi, bool masked);
int ioapic_setup_isa(uint8_t irq, uint8_t vector, uint32_t dest, uint32_t* gsi_out);

#endif