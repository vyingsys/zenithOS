/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef LIB_NUMBER_FORMAT_H
#define LIB_NUMBER_FORMAT_H

#include <stdint.h>

int format_hex(uint64_t value, int min_digits, char out[19]);
int format_dec(int64_t value, int min_digits, char out[22]);
int format_udec(uint64_t value, int min_digits, char out[21]);

#endif