#ifndef TSC_UTILS_H
#define TSC_UTILS_H

#include <stdint.h>

uint64_t rdtsc(void);
uint64_t timeout_ms(uint32_t ms);

#endif