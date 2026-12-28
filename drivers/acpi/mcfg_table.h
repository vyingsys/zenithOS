/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef MEMORY_MAPPED_CONFIGURATION_SPACE_ADDRESS_H
#define MEMORY_MAPPED_CONFIGURATION_SPACE_ADDRESS_H

#include <stdint.h>
#include "sdt.h"

typedef struct {
    uint64_t ecam_base;
    uint16_t segment_group;
    uint8_t first_bus;
    uint8_t last_bus;
    uint32_t rsv0;
} __attribute__((packed)) mcfg_entry_t;
_Static_assert(sizeof(mcfg_entry_t) == 16, "$mcfg_entry_t IS NOT VALID");

typedef struct {
    sdt_t header;
    uint64_t rsv0;
    mcfg_entry_t entries[];
} __attribute__((packed)) mcfg_t;
_Static_assert(sizeof(mcfg_t) == 44, "$mcfg_t IS NOT VALID");

#endif
