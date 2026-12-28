/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <zos/acpi.h>
#include <zos/string.h>
#include <zos/fb.h>
#include <zos/sys/error.h>
#include <zos/acpi/addrspace.h>
#include "gas.h"
#include "sdt.h"
#include "fadt_table.h"
#include "internal.h"

static acpi_fadt_info_t fadt_info;
static bool fadt_valid = false;

int fadt_parse(void) {
    memset(&fadt_info, 0, sizeof(fadt_info));
    fadt_valid = false;
    int ret = 0;
    const sdt_t* fadt_sdt = acpi_find_table("FACP");
    if(fadt_sdt == NULL) return -ENOENT;
    if(fadt_sdt->len < 116) {
        printf("\n@f[ACPI]: Found FADT has invalid length");
        ret = -EINVAL;
        goto out;
    }
    const fadt_t* fadt = (const fadt_t*)fadt_sdt;
    fadt_info.century = fadt->century;
    fadt_info.has_8042 = true;
    fadt_info.has_cmos_rtc = true;
    fadt_info.has_msi = true;
    if(fadt->header.revision >= 3) {
        fadt_info.has_8042 = (fadt->iapc_boot_arch & (1U << 1));
        fadt_info.has_cmos_rtc = !(fadt->iapc_boot_arch & (1U << 5));
        fadt_info.has_msi = !(fadt->iapc_boot_arch & (1U << 3));
    }
    if((fadt->header.len >= offsetof(fadt_t, reset_value) + sizeof(fadt->reset_value)) && 
        (fadt->flags & (1U << 10)) &&
        (fadt->reset_reg.address != 0) &&
        (fadt->reset_reg.address_space_id < ACPI_UNSUPPORTED_ADDR_SPACE)) {
        fadt_info.reset.reset_address = fadt->reset_reg.address;
        fadt_info.reset.reset_space = fadt->reset_reg.address_space_id;
        fadt_info.reset.reset_value = fadt->reset_value;
        fadt_info.reset_supported = true;
    }
    fadt_valid = true;

    out:
        acpi_release_table(fadt_sdt);
        return ret;
}

const acpi_fadt_info_t* acpi_get_fadt_info(void) {
    if(!fadt_valid) return NULL;
    return (const acpi_fadt_info_t*)&fadt_info;
}
