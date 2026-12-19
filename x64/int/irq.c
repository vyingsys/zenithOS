/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <zos/fb.h>
#include <zos/panic.h>
#include <zos/sys/error.h>
#include <zos/irq.h>
#include <zos/lapic.h>
#include <zos/x64/vectors.h>
#include "frame.h"
#include "pic.h"
#include "isr.h"

#define IRQ_VEC_BASE 32
#define IRQ_VEC_COUNT (256 - IRQ_VEC_BASE)
_Static_assert(IRQ_VEC_COUNT == sizeof(irq_stub_table) / sizeof(irq_stub_table[0]), "irq_table size must match irq_stub_table");

static const irq_desc_t* irq_table[IRQ_VEC_COUNT];
static uint32_t irq_unhandled[IRQ_VEC_COUNT];

int irq_register(uint8_t vec, const irq_desc_t* d) {
    if(d == NULL) return -EINVAL;
    if(d->fn == NULL) return -EINVAL;
    if(!vec_is_fixed(vec)) return -EINVAL;
    const irq_desc_t* expected = NULL;
    if(!__atomic_compare_exchange_n(&irq_table[vec - IRQ_VEC_BASE], &expected, d, false, __ATOMIC_RELEASE, __ATOMIC_RELAXED)) {
        return -EEXIST;
    }
    return 0;
}

int irq_alloc(const irq_desc_t* d, uint8_t* out_vec) {
    (void)d; (void)out_vec;
    return -ENOSYS;
}

void irq_handler(interrupt_frame* frame) {
    if((frame->int_no < 32) || (frame->int_no > 255)) panic("irq: received exception as irq");
    if(((frame->int_no >= MASTER_VECTOR_MAP) && (frame->int_no <= (SLAVE_VECTOR_MAP + 7))) || frame->int_no == VEC_SPURIOUS) return;
    const irq_desc_t* d = __atomic_load_n(&irq_table[frame->int_no - IRQ_VEC_BASE], __ATOMIC_ACQUIRE);
    if(d == NULL) {
        uint32_t prev = __atomic_fetch_add(&irq_unhandled[frame->int_no - IRQ_VEC_BASE], 1, __ATOMIC_RELAXED);
        if(prev == 0) printf("\n@w[IRQ]: Vector %u unhandled", frame->int_no);
    } else {
        d->fn(frame, d->ctx);
    }
    lapic_eoi();
}
