/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef MM_INIT_H
#define MM_INIT_H

#include <stdbool.h>
#include <zos/bootInfo.h>

void early_mm_init(BootInfo* info, BootInfo* vinfo);
bool mm_init(const BootInfo* vinfo);

#endif