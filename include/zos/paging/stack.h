/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef MM_PAGING_STACK_H
#define MM_PAGING_STACK_H

#include <stdint.h>

int stack_guard_init(void);
void* stack_alloc(uint8_t order);
int stack_free(void* top);

#endif