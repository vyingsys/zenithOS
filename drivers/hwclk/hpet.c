/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <zos/hpet.h>
#include <zos/acpi.h>
#include <zos/fb.h>
#include <zos/paging/mmio.h>
#include <zos/compile/limits.h>

#define HPET_CAPABILITY_REG 0x000

static volatile uint64_t* hpet_base = NULL;
static uint32_t hpet_period = 0;
static bool counter_is_64bit = false;

static uint64_t hpet_read(uint64_t reg) {
    return hpet_base[reg / 8];
}

bool hpet_init(void) {
    const acpi_hpet_info_t* hpet = acpi_get_hpet_info();
    if(hpet == NULL) return false;
    hpet_base = ioremap(hpet->phys, PAGE_SIZE);
    if(hpet_base == NULL) {
        printf("\n@f[HPET]: Could not remap HPET");
        return false;
    }
    uint64_t cap = hpet_read(HPET_CAPABILITY_REG);
    uint8_t comparators = ((cap >> 8) & 0x1F) + 1;
    bool counter = cap & (1ULL << 13);
    uint32_t period = cap >> 32;
    if((period == 0) || (period > 100000000)) return false;
    hpet_period = period;
    counter_is_64bit = counter;
    printf("\n@s[HPET]: Period: %x / Counter: %s / Comparators: %u", period, (counter) ? "64 BITS" : "32 BITS", comparators);
    return true;
}