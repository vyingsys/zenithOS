/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <zos/acpi.h>
#include <zos/string.h>
#include <zos/fb.h>
#include <zos/sys/error.h>
#include <zos/mm/slub.h>
#include "sdt.h"
#include "mcfg_table.h"
#include "internal.h"

static acpi_mcfg_info_t mcfg_info;
static bool mcfg_valid = false;

static void mcfg_add_entry(uint64_t base, uint16_t segment, uint8_t bus_start, uint8_t bus_end) {
    acpi_mcfg_entry_t* e = &mcfg_info.entries[mcfg_info.entry_count++];
    e->base = base;
    e->segment = segment;
    e->bus_start = bus_start;
    e->bus_end = bus_end;
}

int mcfg_parse(void) {
    memset(&mcfg_info, 0, sizeof(mcfg_info));
    mcfg_valid = false;
    int ret = 0;
    const sdt_t* mcfg_sdt = acpi_find_table("MCFG");
    if(mcfg_sdt == NULL) return -ENOENT;
    if(mcfg_sdt->len < sizeof(mcfg_t)) {
        printf("\n@f[ACPI]: Found MCFG has length less than $mcfg_t");
        ret = -EINVAL;
        goto out;
    }
    if((mcfg_sdt->len - sizeof(mcfg_t)) % sizeof(mcfg_entry_t) != 0) {
        printf("\n@f[ACPI]: Found MCFG has entries with non-standard length or table is truncated\n @tEntries total lenght: %x | Size of $mcfg_entry_t: %x",
        mcfg_sdt->len - sizeof(mcfg_t), sizeof(mcfg_entry_t));
        ret = -EINVAL;
        goto out;
    }
    uint32_t entries = (mcfg_sdt->len - sizeof(mcfg_t)) / sizeof(mcfg_entry_t);
    if(entries == 0) {
        ret = -EINVAL;
        goto out;
    }
    mcfg_info.entries = kmalloc(entries * sizeof(acpi_mcfg_entry_t));
    if(mcfg_info.entries == NULL) {
        ret = -ENOMEM;
        goto out;
    }
    const mcfg_t* mcfg = (const mcfg_t*)mcfg_sdt;
    for(uint32_t i = 0; i < entries; i++) {
        const mcfg_entry_t* entry = &mcfg->entries[i];
        if(entry->ecam_base == 0 || (entry->ecam_base % 0x100000) != 0) {
            printf("\n@f[MCFG]: ECAM base of entry %u is either NULL or not aligned to 1MiB (%x)", i, entry->ecam_base);
            continue;
        }
        if(entry->last_bus < entry->first_bus) {
            printf("\n@f[MCFG]: Entry %u / Last bus (%u) is less than first bus (%u)", i, entry->last_bus, entry->first_bus);
            continue;
        }
        mcfg_add_entry(entry->ecam_base, entry->segment_group, entry->first_bus, entry->last_bus);
    }
    if(mcfg_info.entry_count == 0) {
        kfree(mcfg_info.entries);
        mcfg_info.entries = NULL;
        printf("\n@f[MCFG]: No valid entries found");
        ret = -EINVAL;
        goto out;
    }
    mcfg_valid = true;
    ret = 0;

    out:
        acpi_release_table(mcfg_sdt);
        return ret;
}

const acpi_mcfg_info_t* acpi_get_mcfg_info(void) {
    if(!mcfg_valid) return NULL;
    return (const acpi_mcfg_info_t*)&mcfg_info;
}
