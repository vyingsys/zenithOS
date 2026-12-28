/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef EARLY_PAGE_ALLOC_H
#define EARLY_PAGE_ALLOC_H

#include <stdint.h>

void* epa_early_map(uint64_t phys, uint64_t size);
void epa_early_unmap(uint64_t virt, uint64_t size);

#endif
