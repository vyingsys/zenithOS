/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef IRQ_INSTALL_H
#define IRQ_INSTALL_H

#include <stdint.h>
#include <zos/x64/vectors.h>
#include <zos/x64/percpu.h>

struct interrupt_frame;
typedef struct irq_desc {
    void (*fn)(struct interrupt_frame* f, void* ctx);
    void* ctx;
    const char* name;
} irq_desc_t;

typedef struct irq_desc_list {
    const irq_desc_t* desc[VEC_POOL_COUNT];
} irq_desc_list_t;

int irq_register(uint8_t vec, const irq_desc_t* d);
int irq_alloc(const irq_desc_t* d, uint8_t* out_vec, percpu_t* target);
void irq_free(uint8_t vec, percpu_t* target);
int irq_alloc_block(const irq_desc_t* const* descs, uint32_t count, percpu_t* target, uint8_t* out_base);

#endif