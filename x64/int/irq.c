/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <zos/fb.h>
#include <zos/panic.h>
#include <zos/sys/error.h>
#include <zos/irq.h>
#include <zos/lapic.h>
#include "frame.h"
#include "pic.h"

static irq_handler_t irq_table[224];

int irq_install_handler(uint8_t vector, irq_handler_t handler) {
    if(handler == NULL) {
        return -EINVAL;
    }
    if((vector < 0x30) || (vector > 0xFE)) {
        return -EINVAL;
    }
    irq_handler_t expected = NULL;
    bool ok = __atomic_compare_exchange_n(&irq_table[vector - 32], &expected, handler, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
    if(ok == false) return -EEXIST;
    return 0;
}

void irq_handler(interrupt_frame* frame);
void irq_handler(interrupt_frame* frame) {
    if(frame->int_no < 32 || frame->int_no > 255) {
        panic("irq: received invalid irq");
    }
    if(((frame->int_no >= MASTER_VECTOR_MAP) && (frame->int_no <= (SLAVE_VECTOR_MAP + 7))) || frame->int_no == 0xFF) return;
    irq_handler_t handler = __atomic_load_n(&irq_table[frame->int_no - 32], __ATOMIC_ACQUIRE);
    if(handler == NULL) {
        printf("\n@w[IRQ]: Handler is NULL");
    } else {
        handler(frame);
    }
    lapic_eoi();
}