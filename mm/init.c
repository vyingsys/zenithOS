/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <stdbool.h>
#include <zos/fb.h>
#include <zos/bootInfo.h>
#include <zos/memblock.h>
#include <zos/mm/buddy.h>
#include <zos/mm/page.h>
#include <zos/mm/slub.h>
#include <zos/mm/init.h>

extern void early_page_init(BootInfo* info, BootInfo* vinfo);
extern void epa_destroy_identity(void);
extern void setup_buddy(void);
extern bool fpa_takeover(const BootInfo* info);

void early_mm_init(BootInfo* info, BootInfo* vinfo) {
    setup_memblock(info);
    early_page_init(info, vinfo);
    metadata_init(vinfo);
}

bool mm_init(const BootInfo* vinfo) {
    setup_buddy();
    epa_destroy_identity();
    if(slub_init_global() < 0) {
        printf("\n@f[SLUB]: Could not init!");
        return false;
    }
    if(!fpa_takeover(vinfo)) {
        printf("\n@f[FPA]: Could not init!");
        return false;
    }
    return true;
}
