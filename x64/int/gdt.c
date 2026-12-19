/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <zos/compile/limits.h>
#include <zos/x64/percpu.h>
#include <zos/x64/segments.h>
#include "gdt.h"
#include "tss.h"

extern void lgdt(GDTDesc_t *gdtr);

typedef struct {
    gdt_entry_t entries[6];
    TSSDesc_t   tss;
} __attribute__((packed)) __attribute__((aligned(64))) gdt_table_t;

static gdt_table_t cpu_gdt[MAX_SUPPORTED_CPUS];

static void gdt_add_entry(gdt_table_t* gdt_table, int index, uint32_t base, uint32_t limit, 
                          uint8_t access, uint8_t flags) {
    gdt_table->entries[index].limit_lo  = limit & 0xFFFF;
    gdt_table->entries[index].limit_hi  = (limit >> 16ULL) & 0xF;
    gdt_table->entries[index].base_lo   = base & 0xFFFF;
    gdt_table->entries[index].base_mid  = (base >> 16ULL) & 0xFF;
    gdt_table->entries[index].base_hi   = (base >> 24ULL) & 0xFF;
    gdt_table->entries[index].access    = access | 1;
    gdt_table->entries[index].flags     = flags & 0xF;
}

void gdt_init_table(uint32_t id) {
    gdt_table_t* gdt = &cpu_gdt[id];
    /* NULL */
    gdt_add_entry(gdt, 0, 0, 0, 0, 0);

    /* Kernel Code / Kernel Data */
    uint8_t access_code_ring0 = (GDT_ACCESS_RW << 1ULL) | (GDT_ACCESS_EX << 3) | (GDT_ACCESS_S << 4) | (GDT_ACCESS_RING0 << 5) | (GDT_ACCESS_PRESENT << 7);
    uint8_t access_data_ring0 = (GDT_ACCESS_RW << 1ULL) | (GDT_ACCESS_S << 4) | (GDT_ACCESS_RING0 << 5) | (GDT_ACCESS_PRESENT << 7);
    uint8_t flags_code_ring0  = (GDT_FLAGS_LONGMODE << 1) | (GDT_FLAGS_GRAN_4KB << 3);
    uint8_t flags_data_ring0  = (GDT_FLAGS_GRAN_4KB << 3);

    gdt_add_entry(gdt, 1, 0, 0xFFFFF, access_code_ring0, flags_code_ring0);
    gdt_add_entry(gdt, 2, 0, 0xFFFFF, access_data_ring0, flags_data_ring0);

    /* Placeholder */
    gdt_add_entry(gdt, 3, 0, 0, 0, 0);

    /* User Code / User Data */
    uint8_t access_code_ring3 = (GDT_ACCESS_RW << 1ULL) | (GDT_ACCESS_EX << 3) | (GDT_ACCESS_S << 4) | (GDT_ACCESS_RING3 << 5) | (GDT_ACCESS_PRESENT << 7);
    uint8_t access_data_ring3 = (GDT_ACCESS_RW << 1ULL) | (GDT_ACCESS_S << 4) | (GDT_ACCESS_RING3 << 5) | (GDT_ACCESS_PRESENT << 7);
    uint8_t flags_code_ring3  = (GDT_FLAGS_LONGMODE << 1) | (GDT_FLAGS_GRAN_4KB << 3);
    uint8_t flags_data_ring3  = (GDT_FLAGS_GRAN_4KB << 3);

    gdt_add_entry(gdt, 4, 0, 0xFFFFF, access_data_ring3, flags_data_ring3);
    gdt_add_entry(gdt, 5, 0, 0xFFFFF, access_code_ring3, flags_code_ring3);
}

void gdt_load(percpu_t* cpu) {
    uint64_t id = cpu->cpu_id;
    GDTDesc_t gdtr;
    gdtr.base = (uint64_t)&cpu_gdt[id];
    gdtr.limit = (uint16_t)(sizeof(gdt_table_t) - 1);
    lgdt(&gdtr);
    tss_init(cpu, &cpu_gdt[id].tss);
}
