/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __VIDEO_FB_INFO_INTERNAL_H
#define __VIDEO_FB_INFO_INTERNAL_H

typedef struct {
    uint32_t* ptr;
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    uint32_t bpp;
} fb_info_t;

extern fb_info_t fb;

#endif