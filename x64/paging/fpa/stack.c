/* SPDX-License-Identifier: GPL-2.0-only */
#include <zos/virt.h>
#include <zos/panic.h>
#include <zos/spinlock.h>
#include <zos/compile/limits.h>
#include <zos/mm/buddy.h>
#include <zos/paging/pat.h>
#include <zos/paging/stack.h>
#include <zos/sys/error.h>
#include <zos/fb.h>
#include "fpa.h"
#include "core.h"
#include "vma.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define STACK_GUARD_RANGE_START 0xFFFFBBB000000000ULL
#define STACK_GUARD_RANGE_END 0xFFFFCCC000000000

static struct vma_tree *stack_vt;

int stack_guard_init(void) {
    stack_vt = vma_create_instance(STACK_GUARD_RANGE_START, STACK_GUARD_RANGE_END);
    if(stack_vt == NULL) return -ENOMEM;
    return 0;
}

void* stack_alloc(uint8_t order) {
    void* addr = buddy_alloc(order, ZONE_NORMAL);
    if(addr == NULL) return NULL;
    uint64_t stack_size = ((uint64_t)PAGE_SIZE << order);
    uint64_t rflags = spin_irqsave(&stack_vt->lock);
    uint64_t va = 0;
    if(!vma_find_gap(stack_vt, stack_size + PAGE_SIZE, PAGE_SIZE, 0, 0, &va)) {
        spin_irqrestore(&stack_vt->lock, rflags);
        buddy_free(addr, order);
        return NULL;
    }
    struct vma* new_vma = vma_create_node(va, va + stack_size + PAGE_SIZE, 0, VMA_RESERVING);
    if(new_vma == NULL) {
        spin_irqrestore(&stack_vt->lock, rflags);
        buddy_free(addr, order);
        return NULL;
    }
    if(vma_insert(stack_vt, new_vma, NULL) != 0) {
        vma_free_node(new_vma);
        spin_irqrestore(&stack_vt->lock, rflags);
        buddy_free(addr, order);
        return NULL;
    }
    spin_irqrestore(&stack_vt->lock, rflags);
    page_attribute_t attr = {0};
    attr.exec = false;
    attr.read = true;
    attr.write = true;
    attr.cache = CACHE_WB;
    int ret = pt_map(get_fpa_root(), va + PAGE_SIZE, V2P_ADDR(addr), stack_size, &attr);
    if(ret != 0) {
        rflags = spin_irqsave(&stack_vt->lock);
        vma_remove(stack_vt, new_vma);
        spin_irqrestore(&stack_vt->lock, rflags);
        buddy_free(addr, order);
        return NULL;
    }
    __atomic_fetch_and(&new_vma->flags, ~VMA_RESERVING, __ATOMIC_RELEASE);
    return (void*)(va + PAGE_SIZE + stack_size);
}

int stack_free(void* top) {
    uint64_t rflags = spin_irqsave(&stack_vt->lock);
    struct vma* vma = vma_find_containing(stack_vt, (uint64_t)top - 1);
    if(vma == NULL) {
        spin_irqrestore(&stack_vt->lock, rflags);
        return -ENOENT;
    }
    if(vma->end != (uint64_t)top) {
        spin_irqrestore(&stack_vt->lock, rflags);
        return -ENOENT;
    }
    if(__atomic_load_n(&vma->flags, __ATOMIC_ACQUIRE) & (VMA_RESERVING | VMA_DYING)) {
        spin_irqrestore(&stack_vt->lock, rflags);
        return -EBUSY;
    }
    __atomic_fetch_or(&vma->flags, VMA_DYING, __ATOMIC_RELEASE);
    spin_irqrestore(&stack_vt->lock, rflags);
    uint64_t stack_size = vma->end - vma->start - PAGE_SIZE;
    uint8_t order = get_order(stack_size);
    uint64_t phys = 0;
    if(!pt_translate(get_fpa_root(), vma->start + PAGE_SIZE, &phys)) {
        __atomic_fetch_and(&vma->flags, ~VMA_DYING, __ATOMIC_RELEASE);
        return -ERANGE;
    }
    uint64_t v = P2V_ADDR(phys);
    int ret = pt_unmap(get_fpa_root(), vma->start + PAGE_SIZE, stack_size);
    if(ret != 0) {
        printf("\n@w[STACK]: Could not unmap range [%x-%x) with error %d, leak!", vma->start + PAGE_SIZE, vma->start + PAGE_SIZE + stack_size, ret);
        return ret;
    }
    buddy_free((void*)v, order);
    rflags = spin_irqsave(&stack_vt->lock);
    vma_remove(stack_vt, vma);
    spin_irqrestore(&stack_vt->lock, rflags);
    return 0;
}