/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef VIRTUAL_MEMORY_PUBLIC_H
#define VIRTUAL_MEMORY_PUBLIC_H

#include <stdint.h>
#include <stddef.h>

#define PAGE_OFFSET 0xFFFF888000000000ULL

#define P2V(addr) ((void*)(addr) + PAGE_OFFSET)
#define V2P(addr) ((void*)(addr) - PAGE_OFFSET)
#define P2V_ADDR(addr) ((uint64_t)(addr) + PAGE_OFFSET)
#define V2P_ADDR(addr) ((uint64_t)(addr) - PAGE_OFFSET)

#define MMIO_OFFSET 0xFFFFAAA000000000ULL
#define MMIO_RANGE_START MMIO_OFFSET
#define MMIO_RANGE_END 0xFFFFBBB000000000ULL

#endif