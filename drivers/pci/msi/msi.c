/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <stddef.h>
#include <zos/x64/percpu.h>
#include <zos/sys/error.h>
#include <zos/sys/bug.h>
#include <zos/irq.h>
#include "../internal.h"

#define MSI_MESSAGE_CONTROL 0x02
#define MSI_ADDR_LO_REG 0x04
#define MSI_ADDR_HI_REG 0x08
#define MSI_DATA32_REG 0x08
#define MSI_DATA64_REG 0x0C
#define MSI_MASK32_REG 0x0C
#define MSI_MASK64_REG 0x10

#define MSI_ENABLE (1U << 0)
#define MSI_64BIT_DEVICE (1U << 7)
#define MSI_VECTOR_MASK (1U << 8)

#define MSIX_MESSAGE_CONTROL 0x02
#define MSIX_BIR 0x04

#define MSIX_FUNCTION_MASK (1U << 14)
#define MSIX_ENABLE (1U << 15)

static int msi_setup(pci_dev_t* dev, uint32_t addr, uint32_t data) {
    BUG_ON(dev == NULL);
    if(dev->msi_cap == 0) return -ENOTSUP;
    uint16_t msg_ctrl = pci_cfg_read16(dev->cfg, dev->msi_cap + MSI_MESSAGE_CONTROL);
    bool is64 = (msg_ctrl & MSI_64BIT_DEVICE);
    pci_cfg_write32(dev->cfg, dev->msi_cap + MSI_ADDR_LO_REG, addr);
    if(is64) {
        pci_cfg_write32(dev->cfg, dev->msi_cap + MSI_ADDR_HI_REG, 0);
        pci_cfg_write16(dev->cfg, dev->msi_cap + MSI_DATA64_REG, data);
    } else {
        pci_cfg_write16(dev->cfg, dev->msi_cap + MSI_DATA32_REG, data);
    }
    if(msg_ctrl & MSI_VECTOR_MASK) {
        uint32_t mask = 0;
        uint8_t off = 0;
        if(is64) {
            off = MSI_MASK64_REG;
        } else {
            off = MSI_MASK32_REG;
        }
        mask = pci_cfg_read32(dev->cfg, dev->msi_cap + off);
        mask &= ~0x1;
        pci_cfg_write32(dev->cfg, dev->msi_cap + off, mask);
    }
    msg_ctrl &= ~((1 << 4) | (1 << 5) | (1 << 6));
    msg_ctrl |= MSI_ENABLE;
    pci_cfg_write16(dev->cfg, dev->msi_cap + MSI_MESSAGE_CONTROL, msg_ctrl);
    return 0;
}

static int msix_setup(pci_dev_t* dev, uint32_t addr, uint32_t data) {
    BUG_ON(dev == NULL);
    if(dev->msix_cap == 0) return -ENOTSUP;
    BUG_ON(!(pci_cfg_read16(dev->cfg, REG_COMMAND) & (1U << 1)));
    uint32_t table = pci_cfg_read32(dev->cfg, dev->msix_cap + MSIX_BIR);
    uint8_t bir_nr = table & 0x7;
    uint32_t table_offset = table & ~0x7;
    if(bir_nr > 5) return -EINVAL;
    uint16_t msg_ctrl = pci_cfg_read16(dev->cfg, dev->msix_cap + MSIX_MESSAGE_CONTROL);
    uint32_t entries = (msg_ctrl & 0x7FF) + 1;
    if(((uint64_t)table_offset + entries * 16) > dev->bars[bir_nr].size) return -EINVAL;
    volatile pci_msix_entry_t* msix_table = NULL;
    if(dev->msix_table == NULL) {
        void* bir = pci_map_bar(dev, bir_nr);
        if(bir == NULL) {
            return -ENOMEM;
        }
        msix_table = (volatile pci_msix_entry_t*)(bir + table_offset);
    } else msix_table = dev->msix_table;
    msg_ctrl |= MSIX_ENABLE | MSIX_FUNCTION_MASK;
    pci_cfg_write16(dev->cfg, dev->msix_cap + MSIX_MESSAGE_CONTROL, msg_ctrl);
    msix_table[0].addr_lo = addr;
    msix_table[0].addr_hi = 0ULL;
    msix_table[0].data = data;
    msix_table[0].vector_ctrl &= ~0x1;
    for(uint32_t i = 1; i < entries; i++) {
        msix_table[i].vector_ctrl |= 0x1;
    }
    msg_ctrl = pci_cfg_read16(dev->cfg, dev->msix_cap + MSIX_MESSAGE_CONTROL);
    msg_ctrl &= ~MSIX_FUNCTION_MASK;
    pci_cfg_write16(dev->cfg, dev->msix_cap + MSIX_MESSAGE_CONTROL, msg_ctrl);
    dev->msix_table = msix_table;
    return 0;
}

int pci_request_irq(pci_dev_t* dev, const irq_desc_t* desc, percpu_t* target) {
    if(dev->irq_mode != PCI_DEV_IRQ_NONE) return -EBUSY;
    if(target->apic_id >= 0xFF) return -EINVAL;
    uint8_t out_vec = 0;
    int ret = irq_alloc(desc, &out_vec, target);
    if(ret < 0) return ret;
    uint32_t address = 0xFEE00000 | (target->apic_id << 12);
    uint32_t data = out_vec;
    pci_irq_mode_t irq_mode = PCI_DEV_IRQ_MSIX;
    ret = msix_setup(dev, address, data);
    if(ret == -ENOTSUP) {
        ret = msi_setup(dev, address, data);
        irq_mode = PCI_DEV_IRQ_MSI;
    }
    if(ret < 0) {
        irq_free(out_vec, target);
        return ret;
    }
    uint16_t cmd = pci_cfg_read16(dev->cfg, REG_COMMAND);
    cmd |= (1U << 10);
    pci_cfg_write16(dev->cfg, REG_COMMAND, cmd);
    dev->irq_mode = irq_mode;
    dev->vec = out_vec;
    dev->target = target;
    return 0;
}

void pci_free_irq(pci_dev_t* dev) {
    BUG_ON(dev == NULL);
    switch(dev->irq_mode) {
        case PCI_DEV_IRQ_MSIX: {
            BUG_ON(dev->msix_cap == 0);
            BUG_ON(dev->msix_table == NULL);
            dev->msix_table[0].vector_ctrl |= 0x1;
            (void)dev->msix_table[0].vector_ctrl;
            uint16_t msg_ctrl = pci_cfg_read16(dev->cfg, dev->msix_cap + MSIX_MESSAGE_CONTROL);
            msg_ctrl &= ~MSIX_ENABLE;
            pci_cfg_write16(dev->cfg, dev->msix_cap + MSIX_MESSAGE_CONTROL, msg_ctrl);
            break;
        }
        case PCI_DEV_IRQ_MSI: {
            BUG_ON(dev->msi_cap == 0);
            uint16_t msg_ctrl = pci_cfg_read16(dev->cfg, dev->msi_cap + MSI_MESSAGE_CONTROL);
            msg_ctrl &= ~MSI_ENABLE;
            pci_cfg_write16(dev->cfg, dev->msi_cap + MSI_MESSAGE_CONTROL, msg_ctrl);
            pci_cfg_read16(dev->cfg, dev->msi_cap + MSI_MESSAGE_CONTROL);
            break;
        }
        case PCI_DEV_IRQ_NONE: {
            return;
        }
        default: {
            BUG();
        }
    }
    irq_free(dev->vec, dev->target);
    dev->irq_mode = PCI_DEV_IRQ_NONE;
}
