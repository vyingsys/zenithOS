/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <zos/ioapic.h>
#include <zos/acpi.h>
#include <zos/fb.h>
#include <zos/paging/mmio.h>
#include <zos/spinlock.h>
#include <zos/sys/error.h>
#include <zos/compile/initcall.h>

#define IOAPIC_REGSEL 0x00
#define IOAPIC_WIN 0x10
#define IOAPIC_REG_ID 0x00
#define IOAPIC_REG_VER 0x01
#define IOAPIC_REG_REDTBL 0x10
#define IOAPIC_RED_MASKED (1U << 16)
#define IOAPIC_RED_POL_LOW (1U << 13)
#define IOAPIC_RED_LEVEL (1U << 15)

/* Maximum destination possible due to hardware limit
 * TODO: Maximum can be extended, but it would need IOMMU
 */
#define IOAPIC_MAX_DEST 0xFE

typedef struct {
    volatile uint32_t* base;
    uint32_t gsi_base;
    uint32_t pin_count;
    uint8_t  id;
    spinlock_t lock;
} ioapic_t;

static ioapic_t ioapics[MAX_SUPPORTED_IOAPIC];
static uint8_t ioapic_count;

/* Read and Write are not atomic operations -> lock needs to be taken
 * before calling these functions */
static uint32_t ioapic_read(const ioapic_t* io, uint8_t reg) {
    io->base[IOAPIC_REGSEL / 4] = reg;
    return io->base[IOAPIC_WIN / 4];
}

static void ioapic_write(const ioapic_t* io, uint8_t reg, uint32_t val) {
    io->base[IOAPIC_REGSEL / 4] = reg;
    io->base[IOAPIC_WIN / 4] = val;
}

static void ioapic_mask_all(ioapic_t* io) {
    printf("\n@i[IOAPIC]: Masking...");
    uint64_t rflags = spin_irqsave(&io->lock);
    for(uint32_t i = 0; i < io->pin_count; i++) {
        ioapic_write(io, IOAPIC_REG_REDTBL + 2 * i, IOAPIC_RED_MASKED);
        ioapic_write(io, (IOAPIC_REG_REDTBL + 1) + 2 * i, 0);
    }
    spin_irqrestore(&io->lock, rflags);
}

static ioapic_t* ioapic_find(uint32_t gsi, uint32_t* pin) {
    for(uint8_t i = 0; i < ioapic_count; i++) {
        if((ioapics[i].gsi_base <= gsi) && (gsi < ioapics[i].gsi_base + ioapics[i].pin_count)) {
            *pin = gsi - ioapics[i].gsi_base;
            return &ioapics[i];
        }
    }
    return NULL;
}

/* 0xFFFFFFFF on return means failure */
/* Caller always needs to check return value before writing flags */
#define GSI_INVALID 0xFFFFFFFF
static uint32_t ioapic_isa_to_gsi(uint8_t irq, uint16_t* flags) {
    if(irq > 15) return GSI_INVALID;
    const acpi_madt_info_t* madt = acpi_get_madt_info();
    if(madt == NULL) return GSI_INVALID;
    for(uint8_t i = 0; i < madt->iso_count; i++) {
        const acpi_iso_t* iso = &madt->isos[i];
        if(iso->source == irq) {
            *flags = iso->flags;
            return iso->gsi;
        }
    }
    *flags = 0;
    return irq;
}

static int ioapic_write_entry(ioapic_t* io, uint32_t pin, uint8_t vector, uint32_t dest, uint16_t flags) {
    if(pin >= io->pin_count) return -EINVAL;
    if(dest > IOAPIC_MAX_DEST) return -ERANGE;
    uint8_t polarity = flags & 3;
    uint8_t trigger = (flags >> 2) & 3;
    uint32_t val = vector;
    if(polarity == 3) {
        val |= IOAPIC_RED_POL_LOW;
    }
    if(trigger == 3) {
        val |= IOAPIC_RED_LEVEL;
    }
    val |= IOAPIC_RED_MASKED;
    uint8_t lo_reg = IOAPIC_REG_REDTBL + 2 * pin;
    uint64_t rflags = spin_irqsave(&io->lock);
    ioapic_write(io, lo_reg + 1, dest << 24);
    ioapic_write(io, lo_reg, val);
    spin_irqrestore(&io->lock, rflags);
    return 0;
}

static int ioapic_set_mask(ioapic_t* io, uint32_t pin, bool masked) {
    if(pin >= io->pin_count) return -EINVAL;
    uint8_t lo_reg = IOAPIC_REG_REDTBL + 2 * pin;
    uint64_t rflags = spin_irqsave(&io->lock);
    uint32_t lo = ioapic_read(io, lo_reg);
    if(masked) {
        lo |= IOAPIC_RED_MASKED;
    } else {
        lo &= ~IOAPIC_RED_MASKED;
    }
    ioapic_write(io, lo_reg, lo);
    spin_irqrestore(&io->lock, rflags);
    return 0;
}

static int ioapic_route_gsi(uint32_t gsi, uint8_t vector, uint32_t dest, uint16_t flags) {
    if(dest > IOAPIC_MAX_DEST) return -ERANGE;
    uint32_t pin = 0;
    ioapic_t* io = ioapic_find(gsi, &pin);
    if(io == NULL) return -ENODEV;
    return ioapic_write_entry(io, pin, vector, dest, flags);
}

/* A GSI not covered by any I/O APIC is simply not found -> -ENODEV
 * `masked` -> TRUE: Masks the pin / FALSE: Unmasks the pin */
int ioapic_mask_gsi(uint32_t gsi, bool masked) {
    uint32_t pin = 0;
    ioapic_t* io = ioapic_find(gsi, &pin);
    if(io == NULL) return -ENODEV;
    return ioapic_set_mask(io, pin, masked);
}

/* Vector handler MUST be already installed
 * `gsi_out` can be NULL
 * The device must be ready to fire an interrupt
 * No EOI: interrupt dispatcher already sends EOI after every interrupt
 * `dest` is APIC ID */
int ioapic_setup_isa(uint8_t irq, uint8_t vector, uint32_t dest, uint32_t* gsi_out) {
    if(dest > IOAPIC_MAX_DEST) return -ERANGE;
    uint16_t flags = 0;
    uint32_t gsi = ioapic_isa_to_gsi(irq, &flags);
    if(gsi == GSI_INVALID) return -EINVAL;
    int ret = ioapic_route_gsi(gsi, vector, dest, flags);
    if(ret < 0) return ret;
    ret = ioapic_mask_gsi(gsi, false);
    if(ret < 0) return ret;
    if(gsi_out != NULL) *gsi_out = gsi;
    return 0;
}

static bool ioapic_init(void) {
    if(ioapic_count != 0) return false;
    const acpi_madt_info_t* madt = acpi_get_madt_info();
    if(madt == NULL) return false;
    if(madt->ioapic_count == 0) return false;
    for(uint8_t i = 0; i < madt->ioapic_count; i++) {
        ioapics[i].base = ioremap(madt->ioapics[i].address, PAGE_SIZE);
        if(ioapics[i].base == NULL) {
            printf("\n@f[IOAPIC]: Could not map I/O APIC");
            return false;
        }
        spin_init(&ioapics[i].lock);
        ioapics[i].id = madt->ioapics[i].id;
        ioapics[i].gsi_base = madt->ioapics[i].gsi_base;
        /* No need to take lock here */
        uint32_t reg = ioapic_read(&ioapics[i], IOAPIC_REG_VER);
        uint32_t ver = reg & 0xFF;
        uint32_t pin_count =  ((reg >> 16) & 0xFF) + 1;
        if(pin_count > 120) {
            printf("\n@f[IOAPIC]: Too many pins: %u", pin_count);
            return false;
        }
        ioapics[i].pin_count = pin_count;
        ioapic_count++;
        printf("\n@s[IOAPIC]: VER: %x - Address: %x", ver, madt->ioapics[i].address);
        printf("\n@s[IOAPIC]: ID %u - GSI Base: %x - Pins: %u", madt->ioapics[i].id, madt->ioapics[i].gsi_base, ioapics[i].pin_count);
        ioapic_mask_all(&ioapics[i]);
    }
    return true;
}

static int ioapic_start(void) {
    return ioapic_init() ? 0 : -EIO;
}
arch_initcall(ioapic_start);
