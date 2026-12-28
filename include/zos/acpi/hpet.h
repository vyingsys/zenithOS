/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef HPET_ACPI_H
#define HPET_ACPI_H

#include <stdint.h>

typedef struct {
    uint64_t phys;
    uint8_t number;
    uint16_t min_tick;
} acpi_hpet_info_t;

const acpi_hpet_info_t* acpi_get_hpet_info(void);

#endif