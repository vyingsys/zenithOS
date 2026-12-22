#ifndef EARLY_PAGE_ALLOC_H
#define EARLY_PAGE_ALLOC_H

#include <stdint.h>

void* epa_early_map(uint64_t phys, uint64_t size);

#endif
