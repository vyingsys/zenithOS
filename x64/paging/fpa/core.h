/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef MM_INTERNAL_FPA_CORE_H
#define MM_INTERNAL_FPA_CORE_H

#include "../page_table.h"
#include "fpa.h"
#include <zos/spinlock.h>
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    page_table_t* pml4;
    spinlock_t lock;
} page_root_t;

page_root_t* get_fpa_root(void);
bool pt_translate(page_root_t* root, uint64_t virt, uint64_t* phys);
int pt_map(page_root_t* root, uint64_t virt, uint64_t phys, uint64_t size, const page_attribute_t* attr);
int pt_unmap(page_root_t* root, uint64_t virt, uint64_t size);
bool pt_protect(page_root_t* root, uint64_t virt, uint64_t size, const page_attribute_t* attr);

#endif