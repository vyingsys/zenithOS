/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef LIB_NUMBER_FORMAT_H
#define LIB_NUMBER_FORMAT_H

#include <stdint.h>

const char* format_hex(uint64_t value, int min_digits, char out[32]);
const char* format_dec(int64_t value, int min_digits, char out[32]);
const char* format_udec(uint64_t value, int min_digits, char out[32]);

#endif