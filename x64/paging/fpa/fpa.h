/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef MM_INTERNAL_FPA_H
#define MM_INTERNAL_FPA_H

#include <zos/paging/pat.h>
#include <zos/virt.h>
#include "../page_table.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool read;
    bool write;
    bool exec;
    bool user;
    bool global;
    cache_types_t cache;
} page_attribute_t;

/* Leaves exists only on the last 3 bottom levels, never on a PML4 */
typedef enum {
    PT_LEVEL_PT,
    PT_LEVEL_PD,
    PT_LEVEL_PDPT,
    PT_LEVEL_PML4
} pt_level_t;

#define PTE_ADDR_MASK 0x000FFFFFFFFFF000ULL
#define PDE_ADDR_MASK 0x000FFFFFFFE00000ULL
#define PDPTE_ADDR_MASK 0x000FFFFFC0000000ULL

static inline uint64_t entry_addr(uint64_t entry, pt_level_t level, bool is_leaf) {
    if(!is_leaf) return entry & PTE_ADDR_MASK;
    switch(level) {
        case PT_LEVEL_PT: {
            return entry & PTE_ADDR_MASK;
        }
        case PT_LEVEL_PD: {
            return entry & PDE_ADDR_MASK;
        }
        case PT_LEVEL_PDPT: {
            return entry & PDPTE_ADDR_MASK;
        }
        /* Caller error, can not return any "just" value */
        default: {
            return 0;
        }
    }
}

static inline page_table_t* table_from_entry(uint64_t entry, pt_level_t level) {
    return (page_table_t*)P2V_ADDR(entry_addr(entry, level, false));
}

static inline bool table_is_empty(const page_table_t* table) {
    for(uint16_t i = 0; i < 512; i++) {
        if(table->entries[i] != 0) return false;
    }
    return true;
}

static inline uint64_t flags_to_entry(const page_attribute_t* attr, pt_level_t level) {
    if(level == PT_LEVEL_PML4) return 0;
    if(!attr->read) return 0;
    uint64_t flags = 0;
    if(attr->read) flags |= PG_PRESENT;
    if(attr->write) flags |= PG_WRITABLE;
    if(!attr->exec) flags |= PG_NO_EXEC;
    if(attr->user) flags |= PG_US;
    if(attr->global) flags |= PG_GLOBAL;
    uint8_t idx = pat_idx[attr->cache];
    if(idx & 1) flags |= PG_PWT;
    if(idx & 2) flags |= PG_PCD;
    if(idx & 4) {
        if(level > PT_LEVEL_PT) {
            flags |= PG_PAT_HUGE;
        } else flags |= PG_PAT_PTE;
    }
    if(level > PT_LEVEL_PT) {
        flags |= PG_SIZE;
    }
    return flags;
}

static inline page_attribute_t entry_to_flags(uint64_t entry, pt_level_t level) {
    page_attribute_t attr = {0};
    if(!PTE_IS_PRESENT(entry)) {
        attr.read = false;
        attr.write = false;
        attr.exec = false;
        attr.user = false;
        attr.global = false;
        return attr;
    }
    uint8_t idx = 0;
    if(level > PT_LEVEL_PT) {
        if(entry & PG_PAT_HUGE) {
            idx |= 4;
        }
    } else {
        if(entry & PG_PAT_PTE) {
            idx |= 4;
        }
    }
    if(entry & PG_PCD) {
        idx |= 2;
    }
    if(entry & PG_PWT) {
        idx |= 1;
    }
    attr.cache = pat_idx_code[idx];
    attr.read = true;
    attr.write = (entry & PG_WRITABLE) != 0;
    attr.exec = (entry & PG_NO_EXEC) == 0;
    attr.user = (entry & PG_US) != 0;
    attr.global = (entry & PG_GLOBAL) != 0;
    return attr;
}

/* TODO: REMOVE AND SUBSTITUTE WITH IPI INVLPG */
static inline void invlpg(uint64_t virt) {
    __asm__ volatile("invlpg (%0)" :: "r"(virt) : "memory");
}

static inline void tlb_flush_range(uint64_t virt, uint64_t size) {
    if((size / 4096) > 32) {
        uint64_t cr3;
        __asm__ volatile("mov %%cr3, %0; mov %0, %%cr3" : "=r"(cr3) :: "memory");
    } else {
        for(uint64_t i = 0; i < size; i += 4096) {
            invlpg(virt + i);
        }
    }
    /* IPI TLB SHOOTDOWN */
}

static inline void pte_set(uint64_t* entry, uint64_t val) {
    __atomic_store_n(entry, val, __ATOMIC_RELEASE);
}

page_table_t* alloc_table(void);

#endif