/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <zos/hpet.h>
#include <zos/acpi.h>
#include <zos/fb.h>
#include <zos/paging/mmio.h>
#include <zos/compile/limits.h>
#include <zos/panic.h>
#include <zos/sys/error.h>
#include <zos/compile/initcall.h>

#define HPET_CAPABILITY_REG 0x000
#define HPET_CONFIG_REG 0x010
#define HPET_COUNTER_REG 0x0F0
#define HPET_CFG_ENABLE (1ULL << 0)
#define HPET_CFG_LEGACY (1ULL << 1)

static volatile uint64_t* hpet_base = NULL;
static uint32_t hpet_period = 0;
static bool counter_is_64bit = false;

bool hpet_available(void) {
    return hpet_base != NULL;
}

#define MICROSEC2TICKS(us) (((uint64_t)(us) * 1000000000ULL) / hpet_period)

static uint64_t hpet_read(uint64_t reg) {
    return hpet_base[reg / 8];
}

static void hpet_write(uint64_t reg, uint64_t val) {
    hpet_base[reg / 8] = val;
}

void hpet_wait_us(uint64_t us) {
    if(hpet_base == NULL) panic("hpet: calibration with NULL base");
    uint64_t mask = (counter_is_64bit) ? 0xFFFFFFFFFFFFFFFF : 0xFFFFFFFF;
    uint64_t prev = hpet_read(HPET_COUNTER_REG);
    uint64_t ticks = MICROSEC2TICKS(us);
    uint64_t passed = 0;
    while(passed < ticks) {
        uint64_t now = hpet_read(HPET_COUNTER_REG);
        passed += (now - prev) & mask;
        prev = now;
        __asm__ volatile("pause");
    }
}

void hpet_wait_ms(uint64_t ms) {
    hpet_wait_us(ms * 1000);
}

static bool hpet_init(void) {
    const acpi_hpet_info_t* hpet = acpi_get_hpet_info();
    if(hpet == NULL) return false;
    hpet_base = ioremap(hpet->phys, PAGE_SIZE);
    if(hpet_base == NULL) {
        printf("\n@f[HPET]: Could not remap HPET");
        return false;
    }
    uint64_t cap = hpet_read(HPET_CAPABILITY_REG);
    bool counter = cap & (1ULL << 13);
    uint32_t period = cap >> 32;
    if((period == 0) || (period > 100000000)) return false;
    hpet_period = period;
    counter_is_64bit = counter;
    hpet_write(HPET_CONFIG_REG, (hpet_read(HPET_CONFIG_REG) | HPET_CFG_ENABLE) & ~HPET_CFG_LEGACY);
    return true;
}

static int hpet_start(void) {
    return hpet_init() ? 0 : -ENODEV;
}
postcore_initcall(hpet_start);
