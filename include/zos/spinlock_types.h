/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef SPINLOCK_TYPES_H
#define SPINLOCK_TYPES_H

typedef struct {
    int lock;
} __attribute__((aligned(64))) spinlock_t;

#endif