/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <stdbool.h>
#include <zos/compile/config.h>
#include <zos/numfmt.h>

static const char* format_base(uint64_t value, uint32_t base, uint32_t min_digits, bool is_signed, char buf[32]) {
    uint32_t pos = 32;
    bool neg = false;
    buf[--pos] = '\0';
    uint64_t uval = value;
    if(is_signed && (int64_t)value < 0) {
        neg = true;
        uval = (uint64_t)(-(int64_t)value);
    }
    do {
        uint32_t digit = (uint32_t)(uval % base);
        buf[--pos] = (digit < 10) ? (char)('0' + digit) : (char)(STANDARD_HEX_FMT + digit - 10);
        uval /= base;
    } while(uval != 0);
    uint32_t digits = (32 - 1) - pos;
    while(digits < min_digits && pos > 1) {
        buf[--pos] = '0';
        digits++;
    }
    if(neg && pos > 0) {
        buf[--pos] = '-';
    }
    return &buf[pos];
}

const char* format_hex(uint64_t value, int min_digits, char out[32]) {
    return format_base(value, 16, min_digits, false, out);
}

const char* format_udec(uint64_t value, int min_digits, char out[32]) {
    return format_base(value, 10, min_digits, false, out);
}

const char* format_dec(int64_t value, int min_digits, char out[32]) {
   return format_base(value, 10, min_digits, true, out);
}
