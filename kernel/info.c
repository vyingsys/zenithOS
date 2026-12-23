/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <zos/bootInfo.h>

static BootInfo g_info;

/* After mm_init, everyone must use exclusively `boot_info` */

const BootInfo* boot_info(void) {
    return &g_info;
}

BootInfo* boot_info_slot(void) {
    return &g_info;
}
