/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef GDT_H
#define GDT_H

#include <stdint.h>
#include "tss.h"

typedef struct {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed)) GDTDesc_t;

typedef struct {
    uint16_t limit_lo;
    uint16_t base_lo;
    uint8_t  base_mid;
    uint8_t  access;
    uint8_t  limit_hi : 4;
    uint8_t  flags : 4;
    uint8_t  base_hi;
} __attribute__((packed)) gdt_entry_t;

typedef struct gdt_table {
    gdt_entry_t entries[6];
    TSSDesc_t   tss;
} __attribute__((packed)) __attribute__((aligned(64))) gdt_table_t;

/* Access - [40:47]*/
#define GDT_ACCESS_RW       0x01 // Bit 41
#define GDT_ACCESS_DC       0x01 // Bit 42
#define GDT_ACCESS_EX       0x01 // Bit 43
#define GDT_ACCESS_S        0x01 // Bit 44
#define GDT_ACCESS_RING0    0x00 // Bit [46:45]
#define GDT_ACCESS_RING3    0x03 // Bit [46:45]
#define GDT_ACCESS_PRESENT  0x01 // Bit 47

/* Flags - [55:52]*/
#define GDT_FLAGS_LONGMODE  0x01 // Bit 53
#define GDT_FLAGS_DB        0x00 // Bit 54
#define GDT_FLAGS_GRAN_4KB  0x01 // Bit 55

struct percpu_t;
void gdt_init_table(struct percpu_t * cpu);
void gdt_load(struct percpu_t* cpu);

#endif