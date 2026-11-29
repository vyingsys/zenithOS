// SPDX-License-Identifier: GPL-2.0-only
#include <stdint.h>
#include <stdbool.h>
#include <zos/compile/config.h>
#include <zos/numfmt.h>

int format_hex(uint64_t value, int min_digits, char out[19]) {
    uint8_t pos = 17;
    out[0] = '0';
    out[1] = 'x';
    if(value == 0) {
        out[pos] = '0';
        pos--;
    }
    while(value != 0) {
        uint8_t digit = value % 16;
        out[pos] = (digit < 10) ? ('0' + digit) : (_CONFIG_STANDARD_HEX_FMT + (digit - 10));
        pos--;
        value /= 16;
    }
    while(min_digits) {
        if(pos <= 1) break;
        out[pos] = '0';
        pos--;
        min_digits--;
    }
    uint8_t count = 17 - pos;
    for(int i = 0; i < count; i++) {
        out[2 + i] = out[pos + 1 + i];
    }
    out[2 + count] = '\0';
    return 2 + count;
}

int format_udec(uint64_t value, int min_digits, char out[21]) {
    uint8_t pos = 20;
    if(value == 0) {
        out[pos] = '0';
        pos--;
    }
    while(value != 0) {
        uint8_t digit = value % 10;
        out[pos] = '0' + digit;
        pos--;
        value /= 10;
    }
    while(min_digits) {
        if(pos == 0) break;
        out[pos] = '0';
        pos--;
        min_digits--;
    }
    uint8_t count = 20 - pos;
    for(int i = 0; i < count; i++) {
        out[i] = out[pos + 1 + i];
    }
    out[count] = '\0';
    return count;
}

int format_dec(int64_t value, int min_digits, char out[22]) {
    uint8_t pos = 21;
    uint8_t sign = 0;
    uint64_t abs_value;

    if(value < 0) {
        sign = 1;
        abs_value = (uint64_t)(-(value + 1)) + 1;
    } else {
        abs_value = (uint64_t)value;
    }

    if(abs_value == 0) {
        out[pos] = '0';
        pos--;
    }
    while(abs_value != 0) {
        uint8_t digit = abs_value % 10;
        out[pos] = '0' + digit;
        pos--;
        abs_value /= 10;
    }
    while(min_digits) {
        if(pos == 0) break;
        out[pos] = '0';
        pos--;
        min_digits--;
    }

    uint8_t count = 21 - pos;
    if(sign) {
        out[0] = '-';
    }
    for(int i = 0; i < count; i++) {
        out[sign + i] = out[pos + 1 + i];
    }
    out[sign + count] = '\0';
    return sign + count;
}