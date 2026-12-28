/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef FIXED_ACPI_DESCRIPTOR_TABLE_H
#define FIXED_ACPI_DESCRIPTOR_TABLE_H

#include <stdint.h>
#include "gas.h"
#include "sdt.h"

typedef struct {
    sdt_t header;
    uint32_t firmware_ctrl;
    uint32_t dsdt;
    uint8_t rsv0;
    uint8_t preferred_pm_profile;
    uint16_t sci_int;
    uint32_t smi_cmd;
    uint8_t acpi_enable;
    uint8_t acpi_disable;
    uint8_t s4bios_req;
    uint8_t pstate_count;
    uint32_t pm1a_evt_blk;
    uint32_t pm1b_evt_blk;
    uint32_t pm1a_count_blk;
    uint32_t pm1b_count_blk;
    uint32_t pm2_count_blk;
    uint32_t pm_tmr_blk;
    uint32_t gpe0_blk;
    uint32_t gpe1_blk;
    uint8_t pm1_evt_len;
    uint8_t pm1_count_len;
    uint8_t pm2_count_len;
    uint8_t pm_tmr_len;
    uint8_t gpe0_blk_len;
    uint8_t gpe1_blk_len;
    uint8_t gpe1_base;
    uint8_t cst_count;
    uint16_t p_lvl2_lat;
    uint16_t p_lvl3_lat;
    uint16_t flush_size;
    uint16_t flush_stride;
    uint8_t duty_offset;
    uint8_t duty_width;
    uint8_t day_alrm;
    uint8_t mon_alrm;
    uint8_t century;
    uint16_t iapc_boot_arch;
    uint8_t rsv1;
    uint32_t flags;
    gas_t reset_reg;
    uint8_t reset_value;
    uint16_t arm_boot_arch;
    uint8_t minor_version;
    uint64_t x_firmware_ctrl;
    uint64_t x_dsdt;
    gas_t x_pm1a_evt_blk;
    gas_t x_pm1b_evt_blk;
    gas_t x_pm1a_count_blk;
    gas_t x_pm1b_count_blk;
    gas_t x_pm2_count_blk;
    gas_t x_pm_tmr_blk;
    gas_t x_gpe0_blk;
    gas_t x_gpe1_blk;
    gas_t sleep_control_reg;
    gas_t sleep_status_reg;
    uint64_t hypervisor_id;
} __attribute__((packed)) fadt_t;
_Static_assert(sizeof(fadt_t) == 276, "$fadt_t IS NOT VALID");

#endif