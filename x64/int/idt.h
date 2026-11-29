/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef IDT_H
#define IDT_H

#include <stdint.h>

typedef struct {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed)) IDTDesc_t;

/* GCC SPECIFIC BEHAVIOUR */
typedef struct {
    uint8_t gate : 4;
    uint8_t storage : 1;
    uint8_t dpl : 2;
    uint8_t present : 1;
} __attribute__((packed)) type_attr_t;

typedef struct {
    uint16_t    hdlr_low;
    uint16_t    selector;
    uint8_t     ist;
    type_attr_t type_attr;
    uint16_t    hdlr_mid;
    uint32_t    hdlr_hi;
    uint32_t    reserved;
} __attribute__((packed)) idt_entry_t;

extern void lidt(IDTDesc_t *idtr);

#define ATTR_GATE_INT    0xE
#define ATTR_GATE_TRAP   0xF
#define ATTR_DPL_KRNL    0x0
#define ATTR_DPL_USER    0x3
#define ATTR_PRESENT     0x1
#define IDT_KRNL_BYTE    0x08

void idt_init(void);
void idt_load(void);

#endif