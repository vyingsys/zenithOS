/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __VIDEO_FONT_H
#define __VIDEO_FONT_H

#include <stdint.h>

void font_putc(char c);
void font_clear_screen(uint32_t color);
void font_set_color(uint32_t color);

#endif