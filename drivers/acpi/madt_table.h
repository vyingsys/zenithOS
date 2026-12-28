/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef MULTIPLE_APIC_DESCRIPTOR_TABLE_H
#define MULTIPLE_APIC_DESCRIPTOR_TABLE_H

#include <stdint.h>
#include "sdt.h"

typedef enum {
    MADT_LAPIC          = 0,
    MADT_IOAPIC         = 1,
    MADT_ISO            = 2,
    MADT_LAPIC_NMI      = 4,
    MADT_LAPIC_OVERRIDE = 5,
    MADT_X2APIC         = 9,
    MADT_X2APIC_NMI     = 0xA
} madt_entry_type_t;

typedef struct {
    uint8_t type;
    uint8_t len;
} __attribute__((packed)) madt_entry_header_t;
_Static_assert(sizeof(madt_entry_header_t) == 2, "$madt_entry_header_t IS NOT VALID");

typedef struct {
    madt_entry_header_t header;
    uint8_t processor_id;
    uint8_t apic_id;
    uint32_t flags;
} __attribute__((packed)) madt_lapic_t;
_Static_assert(sizeof(madt_lapic_t) == 8, "$madt_lapic_t IS NOT VALID");

typedef struct {
    madt_entry_header_t header;
    uint8_t id;
    uint8_t rsv;
    uint32_t address;
    uint32_t gsi_base;
} __attribute__((packed)) madt_ioapic_t;
_Static_assert(sizeof(madt_ioapic_t) == 12, "$madt_ioapic_t IS NOT VALID");

typedef struct {
    madt_entry_header_t header;
    uint8_t bus;
    uint8_t source;
    uint32_t gsi;
    uint16_t flags;
} __attribute__((packed)) madt_iso_t;
_Static_assert(sizeof(madt_iso_t) == 10, "$madt_iso_t IS NOT VALID"); 

typedef struct {
    madt_entry_header_t header;
    uint8_t processor_id;
    uint16_t flags;
    uint8_t lint;
} __attribute__((packed)) madt_lapic_nmi_t;
_Static_assert(sizeof(madt_lapic_nmi_t) == 6, "$madt_lapic_nmi_t IS NOT VALID");

typedef struct {
    madt_entry_header_t header;
    uint16_t flags;
    uint32_t processor_id;
    uint8_t lint;
    uint16_t rsv0;
    uint8_t rsv1;
} __attribute__((packed)) madt_x2apic_nmi_t;
_Static_assert(sizeof(madt_x2apic_nmi_t) == 12, "$madt_x2apic_nmi_t IS NOT VALID");

typedef struct {
    madt_entry_header_t header;
    uint16_t rsv;
    uint64_t address;
} __attribute__((packed)) madt_lapic_address_override_t;
_Static_assert(sizeof(madt_lapic_address_override_t) == 12, "$madt_lapic_address_override_t IS NOT VALID");

typedef struct {
    madt_entry_header_t header;
    uint16_t rsv;
    uint32_t x2apic_id;
    uint32_t flags;
    uint32_t processor_id;
} __attribute__((packed)) madt_x2apic_t;
_Static_assert(sizeof(madt_x2apic_t) == 16, "$madt_x2apic_t IS NOT VALID");

typedef struct {
    sdt_t header;
    uint32_t lapic_phys;
    uint32_t flags;
    uint8_t entries[];
} __attribute__((packed)) madt_t;
_Static_assert(sizeof(madt_t) == 44, "$madt_t IS NOT VALID");

#endif