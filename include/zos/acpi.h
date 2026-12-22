/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef ADVANCED_CONFIGURATION_POWER_INTERFACE_H
#define ADVANCED_CONFIGURATION_POWER_INTERFACE_H

#include <stdint.h>
#include <stdbool.h>
#include <zos/compile/limits.h>

/* =-= MADT =-= */
typedef struct {
    uint32_t apic_id;
    uint32_t uid;
    bool enabled;
    bool online_capable;
} acpi_cpu_t;

#define ACPI_UID_ALL 0xFFFFFFFFU
typedef struct {
    uint32_t uid;
    uint16_t flags;
    uint8_t lint;
} acpi_lapic_nmi_t;

typedef struct {
    uint8_t id;
    uint32_t address;
    uint32_t gsi_base;
} acpi_ioapic_t;

typedef struct {
    uint8_t source;
    uint32_t gsi;
    uint16_t flags;
} acpi_iso_t;

#define MAX_SUPPORTED_IOAPIC 8
#define MAX_SUPPORTED_ISO 16
typedef struct {
    uint64_t lapic_phys;
    bool has_8259;

    uint8_t cpu_count;
    acpi_cpu_t cpus[MAX_SUPPORTED_CPUS];

    uint8_t nmi_count;
    acpi_lapic_nmi_t nmis[MAX_SUPPORTED_CPUS];

    uint8_t ioapic_count;
    acpi_ioapic_t ioapics[MAX_SUPPORTED_IOAPIC];

    uint8_t iso_count;
    acpi_iso_t isos[MAX_SUPPORTED_ISO];
} acpi_madt_info_t;

const acpi_madt_info_t* acpi_get_madt_info(void);

/* =-= HPET =-= */
typedef struct {
    uint64_t phys;
    uint8_t  number;
    uint16_t min_tick;
} acpi_hpet_info_t;

const acpi_hpet_info_t* acpi_get_hpet_info(void);

/* Early */
int early_parse_cpu_nr(uint64_t rsdp_phys);

#endif /* ADVANCED_CONFIGURATION_POWER_INTERFACE_H */