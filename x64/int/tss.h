/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef TSS_H
#define TSS_H

#include <stdint.h>

typedef struct tss {
    uint32_t reserved0;
    uint64_t rsp0;
    uint64_t rsp1;
    uint64_t rsp2;
    uint64_t reserved1;
    uint64_t ist[7];
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t iopb;
} __attribute__((packed)) tss_t;

typedef struct tss_desc {
    uint16_t limit_lo;
    uint16_t base_lo;
    uint8_t  base_mid;
    uint8_t  access;
    uint8_t  limit_hi;
    uint8_t  base_hi;
    uint32_t base_upper;
    uint32_t reserved;
} __attribute__((packed)) TSSDesc_t;

#define IST_STACK_SIZE 8192
#define TSS_TYPE_AVAIL_64  0x09   /* Bits [3:0] — 64-bit TSS (Available) */

struct percpu_t;
void tss_init(struct percpu_t* cpu, TSSDesc_t* desc);
void tss_set_ist(tss_t* tss, void* base);

#endif