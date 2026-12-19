/* SPDX-License-Identifier: GPL-2.0-only */
#include <zos/bootInfo.h>
#include <zos/fb.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "raw.h"
#include "fb_internal.h"

fb_info_t fb;

void update_fb(uint64_t addr) {
    fb.ptr = (uint32_t*)addr;
}

void raw_init(uint64_t addr, uint32_t width, uint32_t height, uint32_t pitch, uint32_t bpp) {
    fb.ptr = (uint32_t*)addr;
    fb.width = width;
    fb.height = height;
    fb.pitch = pitch;
    fb.bpp = bpp;
}

void video_raw_putx(uint32_t x, uint32_t y, uint32_t color) {
    if(x >= fb.width || y >= fb.height) return;
    fb.ptr[y * fb.pitch + x] = color;
}
