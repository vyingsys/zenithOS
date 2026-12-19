/* SPDX-License-Identifier: GPL-2.0-only */
#include <zos/rng.h>
#include <stdint.h>

static uint64_t _rng_state[2] = {
    0x8A5CD789635D2DFFULL,
    0x121FD2155C472F96ULL
};

static inline uint64_t _rotl(const uint64_t x, int k) {
    return (x << k) | (x >> (64 - k));
}

uint64_t rand(void) {
    const uint64_t s0 = _rng_state[0];
    uint64_t s1 = _rng_state[1];
    
    // Scrambler '++' per rimuovere artefatti lineari
    const uint64_t result = _rotl(s0 + s1, 17) + s0;

    s1 ^= s0;
    _rng_state[0] = _rotl(s0, 49) ^ s1 ^ (s1 << 21); // a, b
    _rng_state[1] = _rotl(s1, 28);                  // c

    return result;
}

static uint64_t splitmix64(uint64_t* x) {
    *x += 0x9E3779B97F4A7C15ULL;
    uint64_t z = *x;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EB;
    return z ^ (z >> 31);
}

void srand(uint64_t seed) {
    _rng_state[0] = splitmix64(&seed);
    _rng_state[1] = splitmix64(&seed);
}
