/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef PSEUDO_RANDOM_NUMBER_GENERATOR_H
#define PSEUDO_RANDOM_NUMBER_GENERATOR_H

#include <stdint.h>

typedef struct { uint64_t s[2]; } rng_state_t;

uint64_t rand(void);
void srand(uint64_t seed);
void srand_r(rng_state_t* st, uint64_t seed);
uint64_t rand_r(rng_state_t* st);

#endif