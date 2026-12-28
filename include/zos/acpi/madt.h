/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef MADT_ACPI_H
#define MADT_ACPI_H

#include <stdint.h>
#include <stdbool.h>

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

    uint32_t cpu_count;
    acpi_cpu_t* cpus;

    uint32_t nmi_count;
    acpi_lapic_nmi_t* nmis;

    uint32_t ioapic_count;
    acpi_ioapic_t* ioapics;

    uint32_t iso_count;
    acpi_iso_t* isos;
} acpi_madt_info_t;

const acpi_madt_info_t* acpi_get_madt_info(void);

#endif