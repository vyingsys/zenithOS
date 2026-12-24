/* SPDX-License-Identifier: GPL-2.0-only */
#include <zos/rng.h>
#include <stdint.h>

static rng_state_t _rng_state = {
    .s[0] = 0x8A5CD789635D2DFFULL,
    .s[1] = 0x121FD2155C472F96ULL
};

static inline uint64_t _rotl(const uint64_t x, int k) {
    return (x << k) | (x >> (64 - k));
}

static uint64_t splitmix64(uint64_t* x) {
    *x += 0x9E3779B97F4A7C15ULL;
    uint64_t z = *x;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EB;
    return z ^ (z >> 31);
}

uint64_t rand_r(rng_state_t* st) {
    const uint64_t s0 = st->s[0];
    uint64_t s1 = st->s[1];
    const uint64_t result = _rotl(s0 + s1, 17) + s0;
    s1 ^= s0;
    st->s[0] = _rotl(s0, 49) ^ s1 ^ (s1 << 21);
    st->s[1] = _rotl(s1, 28);
    return result;
}

void srand_r(rng_state_t* st, uint64_t seed) {
    st->s[0] = splitmix64(&seed);
    st->s[1] = splitmix64(&seed);
}

uint64_t rand(void) {
    return rand_r(&_rng_state);
}

void srand(uint64_t seed) {
    srand_r(&_rng_state, seed);
}
