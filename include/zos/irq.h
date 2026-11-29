/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef IRQ_INSTALL_H
#define IRQ_INSTALL_H

#include <stdint.h>

struct interrupt_frame;
typedef void (*irq_handler_t)(struct interrupt_frame*);
void irq_install_handler(uint8_t vector, irq_handler_t handler);

#endif