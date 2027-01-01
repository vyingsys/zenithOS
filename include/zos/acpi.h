/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef ADVANCED_CONFIGURATION_POWER_INTERFACE_H
#define ADVANCED_CONFIGURATION_POWER_INTERFACE_H

#include <stdint.h>
#include "acpi/madt.h"
#include "acpi/hpet.h"
#include "acpi/mcfg.h"
#include "acpi/fadt.h"

void early_acpi_parse(uint64_t rsdp_phys);
int acpi_init(uint64_t rsdp_phys);

#endif /* ADVANCED_CONFIGURATION_POWER_INTERFACE_H */