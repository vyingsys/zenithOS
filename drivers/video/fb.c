/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <stdarg.h>
#include <zos/bootInfo.h>
#include <zos/string.h>
#include <zos/numfmt.h>
#include <zos/spinlock.h>
#include "raw.h"
#include "font.h"

static spinlock_t fb_lock;

uint8_t fb_initialised = 0;
void fb_init(BootInfo* info) {
    if(fb_initialised) return;
    raw_init(info->FramebufferAddress, info->FramebufferWidth, info->FramebufferHeight, info->FramebufferPitch, info->FramebufferBpp);
    spin_init(&fb_lock);
    fb_initialised = 1;
}

static void print(const char* str) {
    size_t len = strlen(str);
    for(size_t i = 0; i < len; i++)
        font_putc(str[i]);
}

void fb_break_lock(void) {
    spin_init(&fb_lock);
}

void printf(const char* str, ...) {
    va_list args;
    va_start(args, str);
    uint64_t rflags = spin_irqsave(&fb_lock);
    for(const char* ptr = str; *ptr != '\0'; ptr++) {
        if(*ptr != '@' && *ptr != '%') {
            font_putc(*ptr);
        }
        if(*ptr == '@') {
            ptr++;
            if(*ptr == '\0') break;
            switch(*ptr) {
                case 't': { // TEXT Color
                    font_set_color(0xC8C8C8);
                    break;
                }
                case 'f': { // FATAL Color
                    font_set_color(0xD32F2F);
                    break;
                }
                case 's': { // SUCCESS Color
                    font_set_color(0x00C853);
                    break;
                }
                case 'i': { // INFO Color
                    font_set_color(0x2787F5);
                    break;
                }
                case 'w': { // WARN Color
                    font_set_color(0xF05F13);
                    break;
                }
                case 'd': { // DBG Color
                    font_set_color(0x949494);
                    break;
                }
                case 'a': { // ABORT Color
                    font_set_color(0x5E0D00);
                    break;
                }
                default: {
                    font_putc('@');
                    font_putc(*ptr);
                    break;
                }
            }
        }
        if(*ptr == '%') {
            ptr++;
            if(*ptr == '\0') break;
            uint8_t min_digits = 0;
            while(*ptr >= '0' && *ptr <= '9') {
                min_digits = min_digits * 10 + (*ptr - '0');
                ptr++;
                if(*ptr == '\0') break;
            }
            if(*ptr == '\0') break;
            switch(*ptr) {
                case 'x': {
                    char out[19];
                    format_hex(va_arg(args, uint64_t), min_digits, out);
                    print(out);
                    break;
                }
                case 'd': {
                    char out[22];
                    format_dec(va_arg(args, int64_t), min_digits, out);
                    print(out);
                    break;
                }
                case 'u': {
                    char out[21];
                    format_udec(va_arg(args, uint64_t), min_digits, out);
                    print(out);
                    break;
                }
                case 's': {
                    const char* str_va = va_arg(args, const char*);
                    if(str_va == NULL) str_va = "(null)";
                    print(str_va);
                    break;
                }
                case 'c': {
                    char ch = (char)va_arg(args, int);
                    font_putc(ch);
                    break;
                }
                case '%': {
                    font_putc('%');
                    break;
                }
                default: {
                    font_putc('%');
                    font_putc(*ptr);
                }
            }
        }
    }
    font_set_color(0xC8C8C8);
    spin_irqrestore(&fb_lock, rflags);
}

void clear_screen(void) {
    uint64_t rflags = spin_irqsave(&fb_lock);
    font_clear_screen(0x000000);
    spin_irqrestore(&fb_lock, rflags);
}
