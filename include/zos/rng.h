/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef PSEUDO_RANDOM_NUMBER_GENERATOR_H
#define PSEUDO_RANDOM_NUMBER_GENERATOR_H

#include <stdint.h>

uint64_t rand(void);
void srand(uint64_t seed);

#endif