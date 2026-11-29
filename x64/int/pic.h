/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef PIC_H
#define PIC_H

#define MASTER_COMMAND 0x20
#define MASTER_DATA    0x21
#define SLAVE_COMMAND  0xA0
#define SLAVE_DATA     0xA1

#define PIC_EOI        0x20
#define ICW1_INIT      0x11 // ICW4 Needed
#define ICW4_8086      0x01

#define ICW3_MASTER_CASCADE_IRQ2  0x04
#define ICW3_SLAVE_CASCADE_ID     0x02

#define MASTER_VECTOR_MAP 0x20
#define SLAVE_VECTOR_MAP  0x28

void pic_init(void);

#endif