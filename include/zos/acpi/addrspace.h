/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef ADDRESS_SPACE_ACPI_H
#define ADDRESS_SPACE_ACPI_H

typedef enum {
    ACPI_ADDR_SPACE_MEMORY = 0,
    ACPI_ADDR_SPACE_IO = 1,
    ACPI_ADDR_SPACE_PCI = 2,
    ACPI_UNSUPPORTED_ADDR_SPACE = 3
} acpi_addr_space_t;

#endif