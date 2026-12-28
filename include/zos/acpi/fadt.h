/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef FADT_ACPI_H
#define FADT_ACPI_H

#include <stdint.h>
#include <stdbool.h>
#include "addrspace.h"

typedef struct {
    uint64_t reset_address;
    acpi_addr_space_t reset_space;
    uint8_t reset_value;
} acpi_fadt_reset_t;

typedef struct {
    bool reset_supported;
    acpi_fadt_reset_t reset;
    bool has_8042;
    bool has_cmos_rtc;
    bool has_msi;
    uint8_t century;
} acpi_fadt_info_t;

const acpi_fadt_info_t* acpi_get_fadt_info(void);

#endif