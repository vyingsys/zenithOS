/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef VIDEO_FB_GENERIC_GOP_H
#define VIDEO_FB_GENERIC_GOP_H

#include <zos/bootInfo.h>
#include <stdint.h>

void fb_init(BootInfo* info);
void update_fb(uint64_t addr);
void printf(const char* str, ...);
void fb_break_lock(void);
void clear_screen(void);

#endif