/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef IRQ_INSTALL_H
#define IRQ_INSTALL_H

#include <stdint.h>

struct interrupt_frame;
typedef struct irq_desc {
    void (*fn)(struct interrupt_frame* f, void* ctx);
    void* ctx;
    const char* name;
} irq_desc_t;

int irq_register(uint8_t vec, const irq_desc_t* d);
int irq_alloc(const irq_desc_t* d, uint8_t* out_vec);

#endif