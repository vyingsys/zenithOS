/* SPDX-License-Identifier: GPL-2.0-only */
#include <zos/acpi/mcfg.h>
#include <zos/paging/mmio.h>
#include <zos/sys/error.h>
#include <zos/sys/bug.h>
#include <zos/mm/slub.h>
#include <zos/string.h>
#include <zos/fb.h>
#include "internal.h"
#include <stdint.h>
#include <stddef.h>

static uint32_t win_count = 0;
static pci_win_t* windows = NULL;

int pci_init(void) {
    const acpi_mcfg_info_t* mcfg = acpi_get_mcfg_info();
    if(mcfg == NULL) return -ENOENT;
    if(mcfg->entry_count == 0) {
        printf("\n@f[PCI]: MCFG has 0 entries!");
        return -ENOENT;
    }
    win_count = mcfg->entry_count;
    windows = kmalloc(sizeof(*windows) * win_count);
    if(windows == NULL) {
        printf("\n@f[PCI]: Could not allocate enough PCI windows");
        return -ENOMEM;
    }
    for(uint32_t i = 0; i < win_count; i++) {
        windows[i].bus_start = mcfg->entries[i].bus_start;
        windows[i].bus_end = mcfg->entries[i].bus_end;
        windows[i].segment = mcfg->entries[i].segment;
        uint32_t bus_count = (uint32_t)windows[i].bus_end - (uint32_t)windows[i].bus_start + 1U;
        size_t map_size = (size_t)bus_count * (1ULL << 20);
        windows[i].ptr = ioremap(mcfg->entries[i].base + (mcfg->entries[i].bus_start << 20), map_size);
        if(windows[i].ptr == NULL) {
            printf("\n@f[PCI]: Could not allocate window %u", i);
            continue;
        }
        scan_window(&windows[i]);
    }
    pci_print_dev();
    return 0;
}
