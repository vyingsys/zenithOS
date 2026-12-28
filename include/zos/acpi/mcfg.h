/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef ACPI_MCFG_H
#define ACPI_MCFG_H

#include <stdint.h>

typedef struct {
    uint64_t base;
    uint16_t segment;
    uint8_t bus_start;
    uint8_t bus_end;
} acpi_mcfg_entry_t;

typedef struct {
    uint32_t entry_count;
    acpi_mcfg_entry_t* entries;
} acpi_mcfg_info_t;

const acpi_mcfg_info_t* acpi_get_mcfg_info(void);

#endif