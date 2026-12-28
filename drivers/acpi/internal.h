/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef ACPI_INTERNAL_H
#define ACPI_INTERNAL_H

#include <stdint.h>
#include "sdt.h"

const sdt_t* acpi_find_table(const char* signature);
void acpi_release_table(const sdt_t* table);
int madt_parse(void);
int madt_count_cpus(const sdt_t* sdt);
int hpet_parse(void);
int mcfg_parse(void);
int fadt_parse(void);

#endif /* ACPI_INTERNAL_H */