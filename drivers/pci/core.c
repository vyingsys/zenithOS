/* SPDX-License-Identifier: GPL-2.0-only */
#include <zos/acpi/mcfg.h>
#include <zos/paging/mmio.h>
#include <zos/sys/error.h>
#include <zos/sys/bug.h>
#include <zos/mm/slub.h>
#include <zos/string.h>
#include <zos/compile/initcall.h>
#include <zos/fb.h>
#include <zos/spinlock.h>
#include "internal.h"
#include <stdint.h>
#include <stddef.h>

static uint32_t win_count = 0;
static pci_win_t* windows = NULL;
static spinlock_t pci_dev_lock;
static struct list_head pci_list_dev_head = LIST_HEAD_INIT(pci_list_dev_head);
static spinlock_t pci_drv_lock;
static struct list_head pci_list_driver_head = LIST_HEAD_INIT(pci_list_driver_head);

void pci_enable_memory_space(pci_dev_t* dev) {
    uint16_t command = pci_cfg_read16(dev->cfg, REG_COMMAND);
    pci_cfg_write16(dev->cfg, REG_COMMAND, command | (1U << 1));
}

void pci_disable_memory_space(pci_dev_t* dev) {
    uint16_t command = pci_cfg_read16(dev->cfg, REG_COMMAND);
    pci_cfg_write16(dev->cfg, REG_COMMAND, command & ~(1U << 1));
}

void pci_enable_bus_master(pci_dev_t* dev) {
    uint16_t command = pci_cfg_read16(dev->cfg, REG_COMMAND);
    pci_cfg_write16(dev->cfg, REG_COMMAND, command | (1U << 2));
}

void pci_disable_bus_master(pci_dev_t* dev) {
    uint16_t command = pci_cfg_read16(dev->cfg, REG_COMMAND);
    pci_cfg_write16(dev->cfg, REG_COMMAND, command & ~(1U << 2));
}

void pci_set_drvdata(pci_dev_t* dev, void* data) {
    dev->drvdata = data;
}

void* pci_get_drvdata(const pci_dev_t* dev) {
    return dev->drvdata;
}

uint8_t pci_find_cap(pci_dev_t* dev, uint8_t cap_id) {
    uint16_t status = pci_cfg_read16(dev->cfg, REG_STATUS);
    if(!(status & (1U << 4))) return 0;
    uint8_t off = pci_cfg_read8(dev->cfg, 0x34) & 0xFC;
    for(uint8_t i = 0; i < 48 && off >= 0x40; i++) {
        uint8_t id = pci_cfg_read8(dev->cfg, off);
        if(id == cap_id) return off;
        if(id == 0xFF) return 0;
        off = pci_cfg_read8(dev->cfg, off + 1) & 0xFC;
    }
    return 0;
}

pci_dev_t* pci_find_class(uint8_t class, uint8_t subclass, uint8_t prog_if, pci_dev_t* from) {
    spin_lock(&pci_dev_lock);
    pci_dev_t* d = list_prepare_entry(from, &pci_list_dev_head, node);
    list_for_each_entry_continue(d, &pci_list_dev_head, node) {
        if(d->class == class && d->subclass == subclass && d->prog_if == prog_if) {
            spin_unlock(&pci_dev_lock);
            return d;
        }
    }
    spin_unlock(&pci_dev_lock);
    return NULL;
}

static const pci_device_id_t* pci_match_id(const pci_device_id_t* table, const pci_dev_t* dev) {
    uint32_t dev_class = (dev->class << 16) | (dev->subclass << 8) | (dev->prog_if);
    for(const pci_device_id_t* id = table; id->vendor_id != 0 || id->device_id != 0 || id->class_mask != 0 ; id++) {
        if(((id->vendor_id == PCI_ANY_VENDOR) || (id->vendor_id == dev->vendor_id)) &&
            ((id->device_id == PCI_ANY_DEVICE) || (id->device_id == dev->device_id)) &&
            ((id->class_code & id->class_mask) == (dev_class & id->class_mask))) {
            return id;
        }
    }
    return NULL;
}

static int pci_bind(pci_dev_t* dev, pci_driver_t* drv) {
    const pci_device_id_t* id = pci_match_id(drv->id_table, dev);
    if(id == NULL) return -ENODEV;
    spin_lock(&pci_drv_lock);
    if(dev->driver != NULL) {
        spin_unlock(&pci_drv_lock);
        return -EBUSY;
    }
    dev->driver = drv;
    spin_unlock(&pci_drv_lock);
    int ret = drv->probe(dev, id);
    if(ret != 0) {
        printf("\n@w[PCI]: Driver %s failed to probe device [%02x:%02x.%x] (%d)", drv->name, dev->bus, dev->dev, dev->func, (int64_t)ret);
        spin_lock(&pci_drv_lock);
        dev->driver = NULL;
        dev->drvdata = NULL;
        spin_unlock(&pci_drv_lock);
    }
    return ret;
}

int pci_register_driver(pci_driver_t* driver) {
    if(driver == NULL) return -EINVAL;
    if(driver->probe == NULL) return -EINVAL;
    if(driver->id_table == NULL) return -EINVAL;
    spin_lock(&pci_drv_lock);
    pci_driver_t* drv;
    list_for_each_entry(drv, &pci_list_driver_head, node) {
        if(drv == driver) {
            spin_unlock(&pci_drv_lock);
            return -EEXIST;
        }
    }
    list_add_tail(&driver->node, &pci_list_driver_head);
    spin_unlock(&pci_drv_lock);
    spin_lock(&pci_dev_lock);
    pci_dev_t* d;
    list_for_each_entry(d, &pci_list_dev_head, node) {
        spin_unlock(&pci_dev_lock);
        pci_bind(d, driver);
        spin_lock(&pci_dev_lock);
    }
    spin_unlock(&pci_dev_lock);
    return 0;
}

pci_dev_t* pci_add_device(const pci_dev_t* dev) {
    if(dev == NULL) return NULL;
    pci_dev_t* slot = kmalloc(sizeof(pci_dev_t));
    if(slot == NULL) {
        printf("\n@f[PCI]: Could not allocate device [%02x:%02x.%02x] descriptor", dev->bus, dev->dev, dev->func);
        return NULL;
    }
    memcpy(slot, dev, sizeof(pci_dev_t));
    spin_lock(&pci_dev_lock);
    list_add_tail(&slot->node, &pci_list_dev_head);
    spin_unlock(&pci_dev_lock);
    spin_lock(&pci_drv_lock);
    pci_driver_t* drv;
    list_for_each_entry(drv, &pci_list_driver_head, node) {
        spin_unlock(&pci_drv_lock);
        if(pci_bind(slot, drv) == 0) return slot;
        spin_lock(&pci_drv_lock);
    }
    spin_unlock(&pci_drv_lock);
    return slot;
}

void* pci_map_bar(pci_dev_t* dev, uint8_t bar) {
    if(bar > 5) return NULL;
    uint64_t size = dev->bars[bar].size;
    uint64_t base = dev->bars[bar].base;
    if(size == 0 || (base == 0) || (dev->bars[bar].flags & PCI_BAR_IO)) return NULL;
    return ioremap(base, size);
}

#ifdef PCI_DEBUG
    void pci_print_dev(void) {
        spin_lock(&pci_dev_lock);
        pci_dev_t* d;
        list_for_each_entry(d, &pci_list_dev_head, node) {
            printf("\n@i[PCI]@t: [%02x:%02x.%x] %04x:%04x %02x%02x (Prog IF: %02x) (Header: %02x)",
                d->bus, d->dev, d->func, d->vendor_id, d->device_id, d->class, d->subclass, d->prog_if, d->header_layout);
            if(d->parent != NULL) {
                printf("(parent: [%02x:%02x.%x])", d->parent->bus, d->parent->dev, d->parent->func);
            }
            for(uint8_t i = 0; i < 6; i++) {
                if(d->bars[i].size == 0) continue;
                printf("\n@i-> @tBAR%u\n    @iBase@t: %x | @iSize@t: %x | @iFlags@t: %x", i, d->bars[i].base, d->bars[i].size, d->bars[i].flags);
                if(d->bars[i].flags & PCI_BAR_64BIT) i++;
            }
        }
        spin_unlock(&pci_dev_lock);
    }
#endif

static int pci_init(void) {
    spin_init(&pci_dev_lock);
    spin_init(&pci_drv_lock);
    const acpi_mcfg_info_t* mcfg = acpi_get_mcfg_info();
    if(mcfg == NULL) return -ENOENT;
    if(mcfg->entry_count == 0) {
        printf("\n@f[PCI]: MCFG has 0 entries!");
        return -ENOENT;
    }
    win_count = mcfg->entry_count;
    windows = kmalloc(sizeof(*windows) * win_count);
    if(windows == NULL) {
        printf("\n@f[PCI]: Could not allocate enough PCI windows");
        return -ENOMEM;
    }
    for(uint32_t i = 0; i < win_count; i++) {
        windows[i].bus_start = mcfg->entries[i].bus_start;
        windows[i].bus_end = mcfg->entries[i].bus_end;
        windows[i].segment = mcfg->entries[i].segment;
        uint32_t bus_count = (uint32_t)windows[i].bus_end - (uint32_t)windows[i].bus_start + 1U;
        size_t map_size = (size_t)bus_count * (1ULL << 20);
        windows[i].ptr = ioremap(mcfg->entries[i].base + (mcfg->entries[i].bus_start << 20), map_size);
        if(windows[i].ptr == NULL) {
            printf("\n@f[PCI]: Could not allocate window %u", i);
            continue;
        }
        scan_window(&windows[i]);
    }
    #ifdef PCI_DEBUG
        pci_print_dev();
    #endif
    return 0;
}
subsys_initcall(pci_init);
