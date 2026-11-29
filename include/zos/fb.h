/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef VIDEO_FB_GENERIC_GOP_H
#define VIDEO_FB_GENERIC_GOP_H

#include <zos/bootInfo.h>
#include <stdint.h>

void fb_init(BootInfo* info);
void update_fb(uint64_t addr);
void putc(char c);
void print(const char* str);
void printf(const char* str, ...);
void clear_screen(void);

#endif