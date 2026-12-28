/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <zos/bootInfo.h>
#include <zos/paging/mmio.h>
#include <zos/paging/epa.h>
#include <zos/fb.h>
#include <zos/string.h>
#include <zos/sys/error.h>
#include <zos/compile/limits.h>
#include <zos/acpi.h>
#include "sdt.h"
#include "internal.h"
#include <zos/compile/initcall.h>

#define RSDP_SIGNATURE "RSD PTR "
#define XSDT_SIGNATURE "XSDT"

static const xsdt_t* acpi_xsdt = NULL;
static bool acpi_early = true;

static bool acpi_checksum_ok(const void* ptr, size_t len) {
    uint8_t sum = 0;
    const uint8_t* bytes = ptr;
    for(size_t i = 0; i < len; i++) {
        sum += bytes[i];
    }
    return (sum == 0);
}

static void* acpi_map(uint64_t phys, uint64_t size) {
    if(acpi_early) return epa_early_map(phys, size);
    return mmio_map(phys, size, MMIO_RO, CACHE_WB);
}

static int acpi_unmap(const void* ptr, uint64_t size) {
    if(acpi_early) {
        epa_early_unmap((uint64_t)ptr, size);
        return 0;
    }
    return iounmap((void*)ptr, size);
}

static int acpi_validate_rsdp(uint64_t phys, uint64_t* out_xsdt) {
    const rsdp_t* rsdp = acpi_map(phys, sizeof(rsdp_t));
    if(rsdp == NULL) return -ENOMEM;
    int ret = 0;
    if(memcmp(rsdp, RSDP_SIGNATURE, 8) != 0) {
        ret = -EINVAL;
        goto out;
    }
    if(!acpi_checksum_ok(rsdp, 20)) {
        ret = -EINVAL;
        goto out;
    }
    if(rsdp->revision < 2) {
        ret = -EINVAL;
        goto out;
    }
    if(rsdp->len != sizeof(rsdp_t)) {
        printf("\n@f[ACPI]: Unexpected RSDP length");
        ret = -ENOSYS;
        goto out;
    }
    if(!acpi_checksum_ok(rsdp, rsdp->len)) {
        ret = -EINVAL;
        goto out;
    }
    if(rsdp->xsdt_address == 0) {
        printf("\n@f[ACPI]: No XSDT found in RSDP!");
        ret = -EINVAL;
        goto out;
    }
    *out_xsdt = rsdp->xsdt_address;

    out:
        acpi_unmap(rsdp, sizeof(rsdp_t));
        return ret;
}

static bool acpi_signature_is(const sdt_t* table, const char* signature) {
    return memcmp(table->signature, signature, 4) == 0;
}

static const sdt_t* acpi_map_table(uint64_t phys) {
    const sdt_t* sdt = acpi_map(phys, sizeof(sdt_t));
    if(sdt == NULL) return NULL;
    uint32_t len = sdt->len;
    if(acpi_unmap((const void*)sdt, sizeof(sdt_t)) < 0) {
        printf("\n@f[ACPI]: Unmap failure in $acpi_map_table");
        return NULL;
    }
    if(len < sizeof(sdt_t) || len > PAGE_SIZE_2MB) {
        printf("\n@f[ACPI]: Unexpected table length");
        return NULL;
    }
    sdt = acpi_map(phys, len);
    if(sdt == NULL) return NULL;
    if(!acpi_checksum_ok(sdt, len)) {
        if(acpi_unmap((const void*)sdt, len) < 0) {
            printf("\n@f[ACPI]: Unmap failure in $acpi_map_table");
        }
        return NULL;
    }
    return sdt;
}

static const sdt_t* acpi_find_table_in(const xsdt_t* xsdt, const char* signature) {
    if(xsdt == NULL) return NULL;
    uint32_t entries = (xsdt->header.len - sizeof(sdt_t)) / 8;
    for(uint32_t i = 0; i < entries; i++) {
        const sdt_t* table = acpi_map_table(xsdt->entries[i]);
        if(table == NULL) continue;
        if(acpi_signature_is(table, signature)) return table;
        acpi_release_table(table);
    }
    return NULL;
}

const sdt_t* acpi_find_table(const char* signature) {
    return acpi_find_table_in(acpi_xsdt, signature);
}

void acpi_release_table(const sdt_t* table) {
    if(table != NULL) {
        acpi_unmap(table, table->len);
    }
}

static int acpi_init(uint64_t rsdp_phys) {
    if(acpi_xsdt != NULL) return -EEXIST;
    uint64_t xsdt = 0;
    int ret = acpi_validate_rsdp(rsdp_phys, &xsdt);
    if(ret < 0) return ret;
    const sdt_t* sdt =  acpi_map_table(xsdt);
    if(sdt == NULL) return -EINVAL;
    if(!acpi_signature_is(sdt, XSDT_SIGNATURE) || (sdt->len - sizeof(sdt_t)) % 8 != 0) {
        acpi_unmap(sdt, sdt->len);
        return -EINVAL;
    }
    acpi_xsdt = (xsdt_t*)sdt;
    if(madt_parse() < 0) {
        printf("\n@f[ACPI]: Failed to parse MADT, is it valid?");
        return -EINVAL;
    }
    if(hpet_parse() < 0) {
        printf("\n@w[ACPI]: HPET not available");
    }
    if(mcfg_parse() < 0) {
        printf("\n@w[ACPI]: MCFG not available");
    }
    if(fadt_parse() < 0) {
        printf("\n@w[ACPI]: FADT not available");
    }
    return 0;
}

static int acpi_start(void) {
    return acpi_init(boot_info()->RsdpAddress);
}
core_initcall(acpi_start);

static int early_parse_cpu_nr(uint64_t rsdp_phys) {
    int ret = -EINVAL;
    uint64_t xsdt_addr = 0;
    if(acpi_validate_rsdp(rsdp_phys, &xsdt_addr) < 0) goto out;
    const xsdt_t* xsdt = (const xsdt_t*)acpi_map_table(xsdt_addr);
    if(xsdt == NULL || !acpi_signature_is(&xsdt->header, XSDT_SIGNATURE)) goto out_xsdt;
    const sdt_t* madt = acpi_find_table_in(xsdt, "APIC");
    if(madt == NULL) goto out_xsdt;
    ret = madt_count_cpus(madt);
    acpi_release_table(madt);
    out_xsdt:
        acpi_release_table(&xsdt->header);
    out:
        acpi_early = false;
        return ret;
}

extern uint32_t nr_cpu_ids;
void early_acpi_parse(uint64_t rsdp_phys) {
    int n = early_parse_cpu_nr(rsdp_phys);
    if(n <= 0) {
        printf("\n@f[ACPI]: Early ACPI Parse failed! Fallback to 1 CPU");
        n = 1;
    } else if(n > MAX_SUPPORTED_CPUS) {
        printf("\n@w[ACPI]: Found %d, but kernel was compiled to support %u - Capping!", n, MAX_SUPPORTED_CPUS);
        n = MAX_SUPPORTED_CPUS;
    }
    nr_cpu_ids = n;
    printf("\n@s[ACPI]: Early scan: %d CPU(s)", n);
}
