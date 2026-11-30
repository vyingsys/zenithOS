/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef STANDARD_DESCRIPTOR_TABLE_ACPI_H
#define STANDARD_DESCRIPTOR_TABLE_ACPI_H

#include <stdint.h>

typedef struct {
    char signature[8];
    /* Checksum of first 20 bytes */
    uint8_t checksum;
    char oem_id[6];
    uint8_t revision;
    uint32_t rsdp_address;
    uint32_t len;
    uint64_t xsdt_address;
    /* Checksum of every byte */
    uint8_t extended_checksum;
    uint8_t rsv[3];
} __attribute__((packed)) rsdp_t;
_Static_assert(sizeof(rsdp_t) == 36, "sizeof(rsdp_t) IS NOT 36 BYTES!");

typedef struct {
    char signature[4];
    /* Length, including the header */
    uint32_t len;
    uint8_t revision;
    uint8_t checksum;
    char oem_id[6];
    char oem_table_id[8];
    uint32_t oem_revision;
    uint32_t creator_id;
    uint32_t creator_revision;
} __attribute__((packed)) sdt_t;
_Static_assert(sizeof(sdt_t) == 36, "sizeof(sdt_t) IS NOT 36 BYTES!");

typedef struct {
    sdt_t header;
    uint64_t entries[];
} __attribute__((packed)) xsdt_t;

typedef struct {
    uint8_t  address_space_id;
    uint8_t  register_bit_width;
    uint8_t  register_bit_offset;
    uint8_t  access_size;
    uint64_t address;
} __attribute__((packed)) gas_t;
_Static_assert(sizeof(gas_t) == 12, "sizeof(gas_t) IS NOT 12 BYTES!");

#endif