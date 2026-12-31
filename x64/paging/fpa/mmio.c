/* SPDX-License-Identifier: GPL-2.0-only */
#include <zos/virt.h>
#include <zos/panic.h>
#include <zos/spinlock.h>
#include <zos/compile/limits.h>
#include <zos/paging/pat.h>
#include <zos/paging/mmio.h>
#include <zos/sys/error.h>
#include <zos/fb.h>
#include "fpa.h"
#include "core.h"
#include "vma.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

static struct vma_tree *mmio_vt;

int mmio_init(void) {
    mmio_vt = vma_create_instance(MMIO_RANGE_START, MMIO_RANGE_END);
    if(mmio_vt == NULL) return -ENOMEM;
    return 0;
}

/* Needs IF=1 and not under lock */
void* mmio_map(uint64_t phys, uint64_t size, mmio_prot_t prot, cache_types_t cache) {
    if(size == 0) return NULL;
    if(phys + size < phys) return NULL;
    uint64_t off = phys & (PAGE_SIZE - 1);
    uint64_t base = PAGE_ALIGN(phys);
    uint64_t len = PAGE_ALIGN_UP(off + size);
    if(len < size) return NULL;
    uint64_t align = 0;
    uint64_t phase = 0;
    if(len >= PAGE_SIZE_1G) {
        align = PAGE_SIZE_1G;
    } else if(len >= PAGE_SIZE_2MB) {
        align = PAGE_SIZE_2MB;
    } else {
        align = PAGE_SIZE;
    }
    phase = base & (align - 1);
    page_attribute_t attr = {0};
    /* All members of struct are initialised at zero */
    attr.read = true;
    attr.write = (prot == MMIO_RW);
    attr.cache = cache;
    uint64_t rflags = spin_irqsave(&mmio_vt->lock);
    uint64_t va = 0;
    bool found_gap = vma_find_gap(mmio_vt, len, align, phase, PAGE_SIZE, &va);
    if(!found_gap) {
        goto fail;
    }
    struct vma* vma = vma_create_node(va, va + len, 0, VMA_RESERVING);
    if(vma == NULL) {
        goto fail;
    }
    if(vma_insert(mmio_vt, vma, NULL) != 0) {
        /* La richiesta di insert e' invalida OPPURE c'e' un conflitto (quel NULL sarebbe il parametro dovre vma_insert scrive il vma* di conflict) */
        vma_free_node(vma);
        goto fail;
    }
    spin_irqrestore(&mmio_vt->lock, rflags);
    int err = pt_map(get_fpa_root(), va, base, len, &attr);
    if(err == -EEXIST) panic("mmio: window not clean");
    if(err != 0) {
        rflags = spin_irqsave(&mmio_vt->lock);
        vma_remove(mmio_vt, vma);
        goto fail;
    }

    __atomic_fetch_and(&vma->flags, ~VMA_RESERVING, __ATOMIC_RELEASE);

    return (void*)(va + off);

    fail: {
        spin_irqrestore(&mmio_vt->lock, rflags);
        return NULL;
    }
}

/* Needs IF=1 and not under lock */
void* ioremap(uint64_t phys, uint64_t size) {
    return mmio_map(phys, size, MMIO_RW, CACHE_UC);
}

/* Needs IF=1 and not under lock */
int iounmap(void* virt, uint64_t size) {
    if(size == 0) return -EINVAL;
    uint64_t v = (uint64_t)virt;
    if(v < MMIO_RANGE_START || v >= MMIO_RANGE_END) return -EINVAL;
    uint64_t off = v & (PAGE_SIZE - 1);
    uint64_t va = PAGE_ALIGN(v);
    uint64_t len = PAGE_ALIGN_UP(off + size);
    if(len < size) return -EINVAL;
    uint64_t rflags = spin_irqsave(&mmio_vt->lock);
    struct vma* vma = vma_find_containing(mmio_vt, va);
    if(vma == NULL || vma->start != va || (vma->end - vma->start != len)) {
        spin_irqrestore(&mmio_vt->lock, rflags);
        printf("\n@f[MMIO]: Couldn't find range to unmap. [%x-%x)", va, va + len);
        return -ENOENT;
    }
    if(__atomic_load_n(&vma->flags, __ATOMIC_ACQUIRE) & (VMA_DYING | VMA_RESERVING)) {
        spin_irqrestore(&mmio_vt->lock, rflags);
        return -EBUSY;
    }
    __atomic_fetch_or(&vma->flags, VMA_DYING, __ATOMIC_RELEASE);
    spin_irqrestore(&mmio_vt->lock, rflags);
    int err = pt_unmap(get_fpa_root(), va, len);
    if(err < 0) {
        printf("\n@f[FPA]: Unmap request by mmio unmap failed. [%x-%x)", va, va + len);
        panic("fpa: mmio unmap failure");
    }
    rflags = spin_irqsave(&mmio_vt->lock);
    vma_remove(mmio_vt, vma);
    spin_irqrestore(&mmio_vt->lock, rflags);
    return 0;
}
