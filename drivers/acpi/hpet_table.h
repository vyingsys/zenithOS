/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef HIGH_PRECISION_EVENT_TIMER_H
#define HIGH_PRECISION_EVENT_TIMER_H

#include <stdint.h>
#include "gas.h"
#include "sdt.h"

typedef struct {
    sdt_t header;
    uint32_t et_block_id;
    gas_t base_address;
    uint8_t hpet_number;
    uint16_t min_tick;
    uint8_t page_protection;
} __attribute__((packed)) hpet_t;
_Static_assert(sizeof(hpet_t) == 56, "$hpet_t IS NOT VALID");

#endif