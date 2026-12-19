/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <zos/io.h>
#include "pic.h"

void pic_init(void) {
    outb(MASTER_COMMAND, ICW1_INIT);
    io_wait();
    outb(SLAVE_COMMAND, ICW1_INIT);
    io_wait();

    outb(MASTER_DATA, MASTER_VECTOR_MAP);
    io_wait();
    outb(SLAVE_DATA, SLAVE_VECTOR_MAP);
    io_wait();

    outb(MASTER_DATA, ICW3_MASTER_CASCADE_IRQ2);
    io_wait();
    outb(SLAVE_DATA, ICW3_SLAVE_CASCADE_ID);
    io_wait();

    outb(MASTER_DATA, ICW4_8086);
    io_wait();
    outb(SLAVE_DATA, ICW4_8086);
    io_wait();

    /* Disable PIC IRQs for APIC */
    outb(MASTER_DATA, 0xFF);
    outb(SLAVE_DATA, 0xFF);
    io_wait();
}
