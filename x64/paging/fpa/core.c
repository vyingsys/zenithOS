// SPDX-License-Identifier: GPL-2.0-only
#include <zos/virt.h>
#include <zos/string.h>
#include <zos/panic.h>
#include <zos/fb.h>
#include <zos/mm/buddy.h>
#include <zos/spinlock.h>
#include <zos/compile/limits.h>
#include <zos/sys/error.h>
#include <zos/spinlock.h>
#include "fpa.h"
#include "core.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

static page_root_t root;

page_root_t* get_fpa_root(void) {
    return &root;
}

page_table_t* alloc_table(void) {
    void* addr = buddy_alloc(0, ZONE_NORMAL);
    if(addr == NULL) return NULL;
    memset(addr, 0, sizeof(page_table_t));
    return addr;
}

/* Caller must hold lock */
/* If return value is NULL when alloc == true => OOM */
static uint64_t* walk(page_table_t* pml4, uint64_t virt, pt_level_t target, bool alloc, pt_level_t* reached_level) {
    page_table_t* table = pml4;
    for(int i = PT_LEVEL_PML4; i >= (int)target; i--) {
        uint32_t idx = 0;
        switch(i) {
            case PT_LEVEL_PML4: {
                idx = PML4_INDEX(virt);
                break;
            }
            case PT_LEVEL_PDPT: {
                idx = PDPT_INDEX(virt);
                break;
            }
            case PT_LEVEL_PD: {
                idx = PD_INDEX(virt);
                break;
            }
            case PT_LEVEL_PT: {
                idx = PT_INDEX(virt);
                break;
            }
        }
        uint64_t* entry = &table->entries[idx];
        if(i == (int)target) {
            *reached_level = i;
            return entry;
        }
        if(!PTE_IS_PRESENT(*entry)) {
            if(!alloc) {
                *reached_level = i;
                return entry;
            } else {
                page_table_t* new_table = alloc_table();
                if(new_table == NULL) {
                    return NULL;
                }
                pte_set(entry, V2P_ADDR(new_table) | PG_PRESENT | PG_WRITABLE);
            }
        }
        if((i == PT_LEVEL_PD || i == PT_LEVEL_PDPT) && (*entry & PG_SIZE)) {
            *reached_level = i;
            return entry;
        }
        table = P2V(entry_addr(*entry, i, false));
    }
    __builtin_unreachable();
}

bool pt_translate(page_root_t* root, uint64_t virt, uint64_t* phys) {
    pt_level_t level = 0;
    uint64_t rflags = spin_irqsave(&root->lock);
    uint64_t* addr_ptr = walk(root->pml4, virt, PT_LEVEL_PT, false, &level);
    if(!PTE_IS_PRESENT(*addr_ptr)) {
        *phys = ~0ULL;
        spin_irqrestore(&root->lock, rflags);
        return false;
    }
    uint64_t addr = entry_addr(*addr_ptr, level, true);
    uint64_t offset = virt & ((1ULL << (12 + 9 * level)) - 1);
    *phys = addr + offset;
    spin_irqrestore(&root->lock, rflags);
    return true;
}

/* Caller must hold lock */
static bool pt_split(uint64_t* entry, pt_level_t level) {
    if(level == PT_LEVEL_PML4 || level == PT_LEVEL_PT) return false;
    if(!(PTE_IS_PRESENT(*entry) && (*entry & PG_SIZE))) return false;
    page_attribute_t attr = entry_to_flags(*entry, level);
    uint64_t phys_base = entry_addr(*entry, level, true);
    page_table_t* new_table = alloc_table();
    if(new_table == NULL) return false;
    uint64_t size = (1ULL << (12 + 9 * (level - 1)));
    for(uint32_t i = 0; i < 512; i++) {
        new_table->entries[i] = (phys_base + i * size) | flags_to_entry(&attr, (pt_level_t)(level - 1));
    }
    pte_set(entry, V2P_ADDR(new_table) | ((attr.user) ? (PG_PRESENT | PG_WRITABLE | PG_US) : (PG_PRESENT | PG_WRITABLE)));
    return true;
}

/* Caller must hold lock */
static void reclaim_one(page_root_t* root, uint64_t a, pt_level_t level) {
    if(level == PT_LEVEL_PT) return;
    pt_level_t lvl = PT_LEVEL_PT;
    uint64_t* e = walk(root->pml4, a, level, false, &lvl);
    if(lvl != level) return;
    if(!PTE_IS_PRESENT(*e) || (*e & PG_SIZE)) return;
    page_table_t* child = table_from_entry(*e, level);
    if(!table_is_empty(child)) return;
    pte_set(e, 0);
    tlb_flush_range(a, 1ULL << (12 + 9 * level));
    buddy_free(child, 0);
}

/* Caller must hold lock */
static void __pt_reclaim(page_root_t* root, uint64_t virt, uint64_t size) {
    for(int l = PT_LEVEL_PD; l <= PT_LEVEL_PDPT; l++) {
        pt_level_t level = (pt_level_t)l;
        uint64_t span = (1ULL << (12 + 9 * level));
        uint64_t a = U64_ALIGN(virt, span);
        uint64_t end = U64_ALIGN_UP(virt + size, span);
        for(; a < end; a += span) reclaim_one(root, a, level);
    }
}

/* Caller must hold lock */
static int __pt_unmap(page_root_t* root, uint64_t virt, uint64_t size) {
    if((virt | size) & (PAGE_SIZE - 1)) return -EINVAL;
    if(size == 0) return -EINVAL;
    if(virt + size < virt) return -EINVAL;
    uint64_t virt_flush = virt;
    uint64_t size_flush = size;
    int ret = 0;
    while(size > 0) {
        pt_level_t reached_level = PT_LEVEL_PT;
        uint64_t* entry = walk(root->pml4, virt, PT_LEVEL_PT, false, &reached_level);
        if(!PTE_IS_PRESENT(*entry)) {
            uint64_t block = 1ULL << (12 + 9 * reached_level);
            uint64_t next  = (virt & ~(block - 1)) + block;
            uint64_t step  = next - virt;
            if(step > size) step = size;
            virt += step;
            size -= step;
            continue;
        }
        uint64_t sz = 1ULL << (12 + 9 * reached_level);
        if((virt & (sz - 1)) == 0 && size >= sz) {
            pte_set(entry, 0);
            virt += sz;
            size -= sz;
        } else {
            if(!pt_split(entry, reached_level)) {
                ret = -ENOMEM;
                goto out;
            }
        }
    }


    out:
        tlb_flush_range(virt_flush, size_flush);
        return ret;
}

int pt_map(page_root_t* root, uint64_t virt, uint64_t phys, uint64_t size, const page_attribute_t* attr) {
    if((virt | phys | size) & (PAGE_SIZE - 1)) return -EINVAL;
    if(virt + size < virt || phys + size < phys) return -EINVAL;
    if(size == 0) return -EINVAL;
    if(attr->read != true) return -EINVAL;
    uint64_t rflags = spin_irqsave(&root->lock);
    uint64_t start = virt;
    int ret = 0;
    
    while(size > 0) {
        pt_level_t lvl = PT_LEVEL_PT;
        uint64_t sz = PAGE_SIZE;
        for(int l = PT_LEVEL_PDPT; l >= PT_LEVEL_PT; l--) {
            sz = 1ULL << (12 + 9 * l);
            if((((virt | phys) & (sz - 1)) == 0) && size >= sz) {
                lvl = (pt_level_t)l;
                break;
            }
        }
        pt_level_t reached_level = 0;
        uint64_t* entry = walk(root->pml4, virt, lvl, true, &reached_level);
        if(entry == NULL) {
            ret = -ENOMEM;
            goto out;
        }
        if(reached_level != lvl) {
            ret = -EEXIST;
            goto out;
        }
        if(!PTE_IS_PRESENT(*entry)) {
            pte_set(entry, phys | flags_to_entry(attr, lvl));
            virt += sz;
            phys += sz;
            size -= sz;
        } else if(lvl > PT_LEVEL_PT && !(*entry & PG_SIZE)) {
            page_table_t* old = table_from_entry(*entry, lvl);
            if(!table_is_empty(old)) {
                ret = -EEXIST;
                goto out;
            }
            pte_set(entry, phys | flags_to_entry(attr, lvl));
            tlb_flush_range(virt, sz);
            buddy_free((void*)old, 0);
            virt += sz;
            phys += sz;
            size -= sz;
        } else {
            ret = -EEXIST;
            goto out;
        }
    }

    out: {
        if(ret != 0 && virt > start) {
            __pt_unmap(root, start, virt - start);
        }
        spin_irqrestore(&root->lock, rflags);
        return ret;
    }
}

int pt_unmap(page_root_t* root, uint64_t virt, uint64_t size) {
    uint64_t rflags = spin_irqsave(&root->lock);
    int ret = __pt_unmap(root, virt, size);
    if(ret == 0) __pt_reclaim(root, virt, size);
    spin_irqrestore(&root->lock, rflags);
    return ret;
}

/* DOES NOT WORK FOR USER PAGES */
bool pt_protect(page_root_t* root, uint64_t virt, uint64_t size, const page_attribute_t* attr) {
    if((virt | size) & (PAGE_SIZE - 1)) return false;
    if(size == 0) return false;
    if(virt + size < virt) return false;
    if(attr->read == false) return false;
    uint64_t rflags = spin_irqsave(&root->lock);
    uint64_t virt_flush = virt;
    uint64_t size_flush = size;
    bool ret = false;
    while(size > 0) {
        pt_level_t reached_level = PT_LEVEL_PT;
        uint64_t* entry = walk(root->pml4, virt, PT_LEVEL_PT, false, &reached_level);
        if(!PTE_IS_PRESENT(*entry)) {
            uint64_t block = 1ULL << (12 + 9 * reached_level);
            uint64_t next  = (virt & ~(block - 1)) + block;
            uint64_t step  = next - virt;
            if(step > size) step = size;
            virt += step;
            size -= step;
            continue;
        }
        uint64_t sz = 1ULL << (12 + 9 * reached_level);
        if((virt & (sz - 1)) == 0 && size >= sz) {
            pte_set(entry, entry_addr(*entry, reached_level, true) | flags_to_entry(attr, reached_level));
            virt += sz;
            size -= sz;
        } else {
            if(!pt_split(entry, reached_level)) {
                ret = false;
                goto out;
            }
        }
    }
    ret = true;

    out: {
        tlb_flush_range(virt_flush, size_flush);
        /* CLFLUSH */
            /* Use clflush only when cache type changes */
            /* Has to be done for every cache line in range with mfence preceding and succeding */
            /* Has to be done on MAPPED addresses */
        /* No wbinvd because it heavily impacts performance */
        spin_irqrestore(&root->lock, rflags);
        return ret;
    } 
}