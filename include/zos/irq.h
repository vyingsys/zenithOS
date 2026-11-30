/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef IRQ_INSTALL_H
#define IRQ_INSTALL_H

#include <stdint.h>

#define IRQ_FIRST_FREE 0x30
#define IRQ_SPURIOUS 0xFF

struct interrupt_frame;
typedef void (*irq_handler_t)(struct interrupt_frame*);
int irq_install_handler(uint8_t vector, irq_handler_t handler);
void irq_handler(struct interrupt_frame* frame);

#endif