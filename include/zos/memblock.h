/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _ZOS_MEMBLOCK_H
#define _ZOS_MEMBLOCK_H

#include <stdint.h>
#include <zos/bootInfo.h>

void setup_memblock(BootInfo* info);
uint64_t memblock_alloc(uint64_t size, const char* name);
void memblock_reserve(uint64_t phys_start, uint64_t size, const char* name);
void memblock_dump(void);
uint64_t memblock_get_max_pfn(void);
uint64_t memblock_get_total_memory(void);

typedef void (*memblock_range_cb)(uint64_t phys_start, uint64_t size, void* ctx);
void memblock_free_all(memblock_range_cb cb, void* ctx);
void memblock_align_state(memblock_range_cb cb, void* ctx);
bool memblock_retired(void);

#endif