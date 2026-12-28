/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <zos/acpi.h>
#include <zos/string.h>
#include <zos/fb.h>
#include <zos/sys/error.h>
#include <zos/acpi/addrspace.h>
#include "sdt.h"
#include "gas.h"
#include "hpet_table.h"
#include "internal.h"

static acpi_hpet_info_t hpet_info;
static bool hpet_valid = false;

int hpet_parse(void) {
    memset(&hpet_info, 0, sizeof(acpi_hpet_info_t));
    hpet_valid = false;
    const sdt_t* hpet_sdt = acpi_find_table("HPET");
    if(hpet_sdt == NULL) return -ENOENT;
    if(hpet_sdt->len < sizeof(hpet_t)) {
        printf("\n@f[ACPI]: Found HPET has length less than $hpet_t (%x vs %x)", hpet_sdt->len, sizeof(hpet_t));
        goto fail;
    }
    const hpet_t* hpet = (const hpet_t*)hpet_sdt;
    if(hpet->base_address.address_space_id != ACPI_ADDR_SPACE_MEMORY) {
        printf("\n@f[ACPI]: Address Space ID of HPET is not MEMORY");
        goto fail;
    }
    if(hpet->base_address.address == 0) {
        printf("\n@f[ACPI]: HPET Address is null");
        goto fail;
    }
    hpet_info.phys = hpet->base_address.address;
    hpet_info.number = hpet->hpet_number;
    hpet_info.min_tick = hpet->min_tick;
    hpet_valid = true;
    acpi_release_table(hpet_sdt);
    return 0;

    fail:
        acpi_release_table(hpet_sdt);
        return -EINVAL;
}

const acpi_hpet_info_t* acpi_get_hpet_info(void) {
    if(!hpet_valid) return NULL;
    return (const acpi_hpet_info_t*)&hpet_info;
}
