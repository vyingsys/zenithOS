/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <zos/ioapic.h>
#include <zos/acpi.h>
#include <zos/fb.h>
#include <zos/paging/mmio.h>

#define IOAPIC_REGSEL 0x00
#define IOAPIC_WIN 0x10
#define IOAPIC_REG_ID 0x00
#define IOAPIC_REG_VER 0x01
#define IOAPIC_REG_REDTBL 0x10
#define IOAPIC_RED_MASKED (1U << 16)

typedef struct {
    volatile uint32_t* base;
    uint32_t gsi_base;
    uint32_t pin_count;
    uint8_t  id;
} ioapic_t;

static ioapic_t ioapics[MAX_SUPPORTED_IOAPIC];
static uint8_t  ioapic_count;

static uint32_t ioapic_read(const ioapic_t* io, uint8_t reg) {
    io->base[IOAPIC_REGSEL / 4] = reg;
    return io->base[IOAPIC_WIN / 4];
}

static void ioapic_write(const ioapic_t* io, uint8_t reg, uint32_t val) {
    io->base[IOAPIC_REGSEL / 4] = reg;
    io->base[IOAPIC_WIN / 4] = val;
}

static void ioapic_mask_all(const ioapic_t* io) {
    printf("\n@i[IOAPIC]: Masking...");
    for(uint32_t i = 0; i < io->pin_count; i++) {
        uint32_t lo = ioapic_read(io, IOAPIC_REG_REDTBL + 2 * i);
        if(!(lo & IOAPIC_RED_MASKED)) {
            printf("\n@i[IOAPIC]: ID %u - Pin %u -> LO: %x", io->id, i, lo);
        }
        ioapic_write(io, IOAPIC_REG_REDTBL + 2 * i, IOAPIC_RED_MASKED);
        ioapic_write(io, (IOAPIC_REG_REDTBL + 1) + 2 * i, 0);
    }
}

bool ioapic_init(void) {
    const acpi_madt_info_t* madt = acpi_get_madt_info();
    if(madt == NULL) return false;
    if(madt->ioapic_count == 0) return false;
    for(uint8_t i = 0; i < madt->ioapic_count; i++) {
        ioapics[i].base = ioremap(madt->ioapics[i].address, PAGE_SIZE);
        if(ioapics[i].base == NULL) {
            return false;
        }
        ioapics[i].id = madt->ioapics[i].id;
        ioapics[i].gsi_base = madt->ioapics[i].gsi_base;
        uint32_t reg = ioapic_read(&ioapics[i], IOAPIC_REG_VER);
        uint32_t ver = reg & 0xFF;
        uint32_t pin_count =  ((reg >> 16) & 0xFF) + 1;
        ioapics[i].pin_count = pin_count;
        ioapic_count++;
        printf("\n@s[IOAPIC]: VER: %x - Address: %x", ver, madt->ioapics[i].address);
        printf("\n@s[IOAPIC]: ID %u - GSI Base: %x - Pins: %u", madt->ioapics[i].id, madt->ioapics[i].gsi_base, ioapics[i].pin_count);
        ioapic_mask_all(&ioapics[i]);
    }
    return true;
}