/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <zos/acpi.h>
#include <zos/string.h>
#include <zos/fb.h>
#include <zos/sys/error.h>
#include <zos/mm/slub.h>
#include "sdt.h"
#include "madt_table.h"
#include "internal.h"

static acpi_madt_info_t madt_info;
static bool madt_valid = false;

static inline bool madt_cpu_usable(uint32_t flags) {
    return (flags & 1) || (flags & 2);   /* enabled || online capable */
}

static void madt_add_cpu(uint32_t apic_id, uint32_t uid, uint32_t flags) {
    if(!madt_cpu_usable(flags)) return;
    bool enabled = flags & 1;
    bool online_capable = flags & 2;
    if(madt_info.cpu_count >= MAX_SUPPORTED_CPUS) {
        printf("\n@w[ACPI]: MADT has more CPU entries than supported, ignoring and capping at %x", MAX_SUPPORTED_CPUS);
        return;
    }
    if(madt_info.cpus != NULL) {
        madt_info.cpus[madt_info.cpu_count].enabled = enabled;
        madt_info.cpus[madt_info.cpu_count].online_capable = online_capable;
        madt_info.cpus[madt_info.cpu_count].apic_id = apic_id;
        madt_info.cpus[madt_info.cpu_count].uid = uid;
    }
    madt_info.cpu_count++;
}

static void madt_add_lapic_nmi(uint32_t uid, uint16_t flags, uint8_t lint) {
    if(lint > 1) {
        printf("\n@w[ACPI]: NMI MADT entry has lint > 1 (%d), ignoring", lint);
        return;
    }
    if(madt_info.nmi_count >= MAX_SUPPORTED_CPUS) {
        printf("\n@w[ACPI]: MADT has more NMI entries than supported, ignoring and capping at %x", MAX_SUPPORTED_CPUS);
        return;
    }
    if(madt_info.nmis != NULL) {
        madt_info.nmis[madt_info.nmi_count].uid = uid;
        madt_info.nmis[madt_info.nmi_count].flags = flags;
        madt_info.nmis[madt_info.nmi_count].lint = lint;
    }
    madt_info.nmi_count++;
}

static void madt_add_ioapic(uint8_t id, uint32_t address, uint32_t gsi_base) {
    if(madt_info.ioapic_count >= MAX_SUPPORTED_IOAPIC) {
        printf("\n@w[ACPI]: MADT has more IOAPIC entries than supported, ignoring and capping at %x", MAX_SUPPORTED_IOAPIC);
        return;
    }
    if(madt_info.ioapics != NULL) {
        madt_info.ioapics[madt_info.ioapic_count].id = id;
        madt_info.ioapics[madt_info.ioapic_count].address = address;
        madt_info.ioapics[madt_info.ioapic_count].gsi_base = gsi_base;
    }
    madt_info.ioapic_count++;
}

static void madt_add_iso(uint8_t bus, uint8_t source, uint32_t gsi, uint16_t flags) {
    if(bus != 0) {
        printf("\n@w[ACPI]: MADT has ISO entry with bus > 0, ignoring");
        return;
    }
    if(madt_info.iso_count >= MAX_SUPPORTED_ISO) {
        printf("\n@w[ACPI]: MADT has more ISO entries than supported, ignoring and capping at %x", MAX_SUPPORTED_ISO);
        return;
    }
    if(madt_info.isos != NULL) {
        madt_info.isos[madt_info.iso_count].source = source;
        madt_info.isos[madt_info.iso_count].gsi = gsi;
        madt_info.isos[madt_info.iso_count].flags = flags;
    }
    madt_info.iso_count++;
}

static int madt_walk(const madt_t* madt) {
    madt_info.lapic_phys = madt->lapic_phys;
    madt_info.has_8259 = (madt->flags & 1);
    const uint8_t* p = madt->entries;
    const uint8_t* end = (const uint8_t*)madt + madt->header.len;
    int ret = 0;
    while(p + sizeof(madt_entry_header_t) <= end) {
        const madt_entry_header_t* head = (const madt_entry_header_t*)p;
        if(head->len < 2 || p + head->len > end)  {
            ret = -EINVAL;
            break;
        }
        switch(head->type) {
            case MADT_LAPIC: {
                if(head->len < sizeof(madt_lapic_t)) {
                    ret = -EINVAL;
                    goto out;
                }
                const madt_lapic_t* lapic = (const madt_lapic_t*)p;
                madt_add_cpu(lapic->apic_id, lapic->processor_id, lapic->flags);
                break;
            }
            case MADT_X2APIC: {
                if(head->len < sizeof(madt_x2apic_t)) {
                    ret = -EINVAL;
                    goto out;
                }
                const madt_x2apic_t* lapic = (const madt_x2apic_t*)p;
                madt_add_cpu(lapic->x2apic_id, lapic->processor_id, lapic->flags);
                break;
            }
            case MADT_LAPIC_NMI: {
                if(head->len < sizeof(madt_lapic_nmi_t)) {
                    ret = -EINVAL;
                    goto out;
                }
                const madt_lapic_nmi_t* nmi = (const madt_lapic_nmi_t*)p;
                madt_add_lapic_nmi((nmi->processor_id == 0xFF) ? ACPI_UID_ALL : nmi->processor_id, nmi->flags, nmi->lint);
                break;
            }
            case MADT_X2APIC_NMI: {
                if(head->len < sizeof(madt_x2apic_nmi_t)) {
                    ret = -EINVAL;
                    goto out;
                }
                const madt_x2apic_nmi_t* nmi = (const madt_x2apic_nmi_t*)p;
                madt_add_lapic_nmi(nmi->processor_id, nmi->flags, nmi->lint);
                break;
            }
            case MADT_IOAPIC: {
                if(head->len < sizeof(madt_ioapic_t)) {
                    ret = -EINVAL;
                    goto out;
                }
                const madt_ioapic_t* ioapic = (const madt_ioapic_t*)p;
                madt_add_ioapic(ioapic->id, ioapic->address, ioapic->gsi_base);
                break;
            }
            case MADT_ISO: {
                if(head->len < sizeof(madt_iso_t)) {
                    ret = -EINVAL;
                    goto out;
                }
                const madt_iso_t* iso = (const madt_iso_t*)p;
                madt_add_iso(iso->bus, iso->source, iso->gsi, iso->flags);
                break;
            }
            case MADT_LAPIC_OVERRIDE: {
                if(head->len < sizeof(madt_lapic_address_override_t)) {
                    ret = -EINVAL;
                    goto out;
                }
                const madt_lapic_address_override_t* lapic_override = (const madt_lapic_address_override_t*)p;
                madt_info.lapic_phys = lapic_override->address;
                break;
            }
            default:
                break;
        }
        p += head->len;
    }

    out:
        return ret;
}

int madt_parse(void) {
    memset(&madt_info, 0, sizeof(madt_info));
    madt_valid = false;
    const sdt_t* madt_sdt = acpi_find_table("APIC");
    if(madt_sdt == NULL) return -ENOENT;
    if(madt_sdt->len < sizeof(madt_t)) {
        printf("\n@f[ACPI]: Found MADT has length less than $madt_t");
        acpi_release_table(madt_sdt);
        return -EINVAL;
    }
    const madt_t* madt = (const madt_t*)madt_sdt;
    int ret = madt_walk(madt);
    if(ret != 0 || madt_info.cpu_count == 0 || madt_info.ioapic_count == 0) {
        ret = -EINVAL;
        goto out;
    }
    madt_info.cpus = kmalloc(madt_info.cpu_count * sizeof(acpi_cpu_t));
    madt_info.ioapics = kmalloc(madt_info.ioapic_count * sizeof(acpi_ioapic_t));
    if(madt_info.nmi_count != 0) madt_info.nmis = kmalloc(madt_info.nmi_count * sizeof(acpi_lapic_nmi_t));
    if(madt_info.iso_count != 0) madt_info.isos = kmalloc(madt_info.iso_count * sizeof(acpi_iso_t));
    if(madt_info.cpus == NULL || madt_info.ioapics == NULL ||
        (madt_info.nmi_count != 0 && madt_info.nmis == NULL) ||
        (madt_info.iso_count != 0 && madt_info.isos == NULL)) {
        kfree(madt_info.cpus);
        kfree(madt_info.ioapics);
        kfree(madt_info.isos);
        kfree(madt_info.nmis);
        memset(&madt_info, 0, sizeof(madt_info));
        ret = -ENOMEM;
        goto out;
    }

    madt_info.cpu_count = madt_info.nmi_count = madt_info.ioapic_count = madt_info.iso_count = 0;
    ret = madt_walk(madt);
    if(ret == 0) madt_valid = true;
    out:
        acpi_release_table(madt_sdt);
        return ret;
}

const acpi_madt_info_t* acpi_get_madt_info(void) {
    if(!madt_valid) return NULL;
    return (const acpi_madt_info_t*)&madt_info;
}

int madt_count_cpus(const sdt_t* sdt) {
    if(sdt->len < sizeof(madt_t)) return -EINVAL;
    const madt_t* madt = (const madt_t*)sdt;
    const uint8_t* p = madt->entries;
    const uint8_t* end = (const uint8_t*)madt + madt->header.len;
    int n = 0;
    while(p + sizeof(madt_entry_header_t) <= end) {
        const madt_entry_header_t* head = (const madt_entry_header_t*)p;
        if(head->len < sizeof(madt_entry_header_t) || p + head->len > end) return -EINVAL;
        if(head->type == MADT_LAPIC) {
            if(head->len < sizeof(madt_lapic_t)) return -EINVAL;
            if(madt_cpu_usable(((const madt_lapic_t*)p)->flags)) n++;
        } else if(head->type == MADT_X2APIC) {
            if(head->len < sizeof(madt_x2apic_t)) return -EINVAL;
            if(madt_cpu_usable(((const madt_x2apic_t*)p)->flags)) n++;
        }
        p += head->len;
    }
    return n;
}
