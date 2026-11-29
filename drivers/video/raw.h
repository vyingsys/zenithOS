/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __VIDEO_RAW_INTERNAL_H
#define __VIDEO_RAW_INTERNAL_H

#include <stdint.h>

void raw_init(uint64_t addr, uint32_t width, uint32_t height, uint32_t pitch, uint32_t bpp);
void video_raw_putx(uint32_t x, uint32_t y, uint32_t color);

#endif