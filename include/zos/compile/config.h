/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __INTERNAL_COMPILE_CONFIG_H
#define __INTERNAL_COMPILE_CONFIG_H

/* This macro is used in every format value -> hex function.
 * Please check lib/numfmt.c for use
 */
#define _CONFIG_STANDARD_HEX_FMT 'A'

#ifndef FONT_SELECTION
    #error "FONT_SELECTION not defined!"
#endif

#define FONT_WIDTH 8

#if FONT_SELECTION == 0
    #define FONT_HEIGHT    16
    #define FONT_GLYPHS    font8x16
    #define FONT_COUNT     256
    #define FONT_MASK(bit) (0x80U >> (bit))
#elif FONT_SELECTION == 1
    #define FONT_HEIGHT    8
    #define FONT_GLYPHS    font8x8_basic
    #define FONT_COUNT     128
    #define FONT_MASK(bit) (1U << (bit))
#else
    #error "FONT_SELECTION not valid!"
#endif

#endif