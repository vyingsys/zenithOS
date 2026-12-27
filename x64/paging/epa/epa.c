/* SPDX-License-Identifier: GPL-2.0-only */
#include <zos/memblock.h>
#include <zos/mm/efi_mmap.h>
#include <zos/bootInfo.h>
#include <zos/virt.h>
#include <zos/string.h>
#include <zos/compile/limits.h>
#include <zos/panic.h>
#include <zos/fb.h>
#include <zos/sys/bug.h>
#include <zos/paging/epa.h>
#include "epa.h"
#include <stdint.h>
#include <stddef.h>

static page_table_t* kernel_pml4 = NULL;

static page_table_t* get_or_alloc_next(page_table_t* table, uint32_t idx, uint64_t flags) {
    if(!PTE_IS_PRESENT(table->entries[idx])) {
        page_table_t* new = (page_table_t*)memblock_alloc(sizeof(page_table_t), "pgtbl");
        memset(new, 0, sizeof(page_table_t));
        table->entries[idx] = (uint64_t)new | INTERMEDIATE_FLAGS_MASK(flags);
    }
    /* TODO(MAXPHYADDR): mask supposes 52 bits of support, but CPU can have less.
     * If the CPU supports 48 bits, a 50 bits address is a certain #PF with RSVD. */
    return (page_table_t*)PTE_GET_ADDR(table->entries[idx]);
}

static page_table_t* get_next(page_table_t* table, uint32_t idx) {
    if(PTE_IS_PRESENT(table->entries[idx])) {
        return (page_table_t*)PTE_GET_ADDR(table->entries[idx]);
    }
    return NULL;
}

static void map_2mb(page_table_t* pml4, uint64_t phys_addr, uint64_t flags, uint64_t off) {
    if(phys_addr % PAGE_SIZE_2MB != 0) panic("epa: tried 2mb map with unaligned phys");
    uint64_t virt = phys_addr + off;
    page_table_t* pdpt = get_or_alloc_next(pml4, PML4_INDEX(virt), flags);
    page_table_t* pd = get_or_alloc_next(pdpt, PDPT_INDEX(virt), flags);
    if(PTE_IS_PRESENT(pd->entries[PD_INDEX(virt)])) panic("epa: tried to map something already mapped");
    pd->entries[PD_INDEX(virt)] = phys_addr | PD_FLAGS_MASK(flags | PG_SIZE);
}

static void map_4kb(page_table_t* pml4, uint64_t phys_addr, uint64_t flags, uint64_t off) {
    if(phys_addr % PAGE_SIZE != 0) panic("epa: tried 4kb map with unaligned phys");
    uint64_t virt = phys_addr + off;
    page_table_t* pdpt = get_or_alloc_next(pml4, PML4_INDEX(virt), flags);
    page_table_t* pd = get_or_alloc_next(pdpt, PDPT_INDEX(virt), flags);
    page_table_t* pt = get_or_alloc_next(pd, PD_INDEX(virt), flags);
    if(PTE_IS_PRESENT(pt->entries[PT_INDEX(virt)])) panic("epa: tried to map something already mapped");
    pt->entries[PT_INDEX(virt)] = phys_addr | PT_FLAGS_MASK(flags);
}

static void map_range(page_table_t* pml4, uint64_t start, uint64_t end, uint64_t flags, uint64_t off) {
    uint64_t aligned_base = PAGE_ALIGN_UP_2MB(start);
    uint64_t aligned_end = PAGE_ALIGN_2MB(end);
    if(aligned_base >= aligned_end) {
        for(uint64_t offset = 0; start + offset < end; offset += PAGE_SIZE) {
            map_4kb(pml4, start + offset, flags, off);
        }
        return;
    }
    for(uint64_t offset = 0; aligned_base + offset < aligned_end; offset += PAGE_SIZE_2MB) {
        map_2mb(pml4, aligned_base + offset, flags, off);
    }
    if(start < aligned_base) {
        for(uint64_t offset = 0; start + offset < aligned_base; offset += PAGE_SIZE) {
            map_4kb(pml4, start + offset, flags, off);
        }
    }
    if(end > aligned_end) {
        for(uint64_t offset = 0; aligned_end + offset < end; offset += PAGE_SIZE) {
            map_4kb(pml4, aligned_end + offset, flags, off);
        }
    }
}

static void build_map(page_table_t* pml4, BootInfo* info) {
    efi_mmap_t mmap;
    efi_mmap_init(&mmap, info->MemoryMap, info->MemoryMapSize, info->MemoryMapDescriptorSize);
    for_each_efi_desc(&mmap, desc) {
        uint64_t base = desc->PhysicalStart;
        uint64_t size = desc->NumberOfPages * 4096;
        uint64_t end = base + size;
        EFI_MEMORY_TYPE type = desc->Type;
        switch(type) {
            case EfiConventionalMemory: {
                map_range(pml4, base, end, PG_PRESENT | PG_WRITABLE | PG_NO_EXEC, PAGE_OFFSET);
                break;
            }
            default:
                break;
        }
    }
    uint64_t fb_4kb = PAGE_ALIGN(info->FramebufferAddress);
    uint64_t fb_real_end = info->FramebufferAddress + info->FramebufferHeight * info->FramebufferPitch * (info->FramebufferBpp / 8);
    uint64_t fb_end = PAGE_ALIGN_UP(fb_real_end);
    map_range(pml4, fb_4kb, fb_end, PG_PRESENT | PG_NO_EXEC | PG_WRITABLE | PG_UNCACHEABLE, PAGE_OFFSET);
    if(!PTE_IS_PRESENT(pml4->entries[PML4_INDEX(PAGE_OFFSET)])) panic("epa: could not make identity mapping");
    pml4->entries[0] = pml4->entries[PML4_INDEX(PAGE_OFFSET)]; // TEMPORARY IDENTITY MAPPING
}

static void build_kernel_map(page_table_t* pml4, BootInfo* info) {
    extern char _kernel_vma[];
    extern char _kernel_vma_end[];
    uint64_t kvma = PAGE_ALIGN((uint64_t)_kernel_vma);
    uint64_t kvma_end = PAGE_ALIGN_UP((uint64_t)_kernel_vma_end);
    uint64_t kernel_size = kvma_end - kvma;
    uint64_t kernel_size_4kb = PAGE_ALIGN_UP(kernel_size);
    uint64_t pages_needed = kernel_size_4kb / PAGE_SIZE;
    uint64_t pages_loaded = PAGE_ALIGN_UP(info->KernelSize) / PAGE_SIZE;
    if(pages_loaded < pages_needed) {
        panic("early page: mismatch between loaded and linked kernel size");
    }
    uint64_t off = kvma - info->KernelPhysBase;
    for(uint64_t curr = 0; curr < kernel_size_4kb; curr += PAGE_SIZE) {
        map_4kb(pml4, info->KernelPhysBase + curr, PG_PRESENT | PG_WRITABLE, off);
    }
}

void early_page_init(BootInfo* info, BootInfo* vinfo) {
    kernel_pml4 = (page_table_t*)memblock_alloc(sizeof(page_table_t), "KRNLPML4");
    memset(kernel_pml4, 0, sizeof(page_table_t));
    build_map(kernel_pml4, info);
    build_kernel_map(kernel_pml4, info);
    memcpy(vinfo, info, sizeof(BootInfo));
    uint8_t* mmap = (uint8_t*)info->MemoryMap;
    uint64_t mmap_size = info->MemoryMapSize;
    uint8_t* nmmap = (uint8_t*)memblock_alloc(mmap_size, "memmap");
    memcpy(nmmap, mmap, mmap_size);
    vinfo->MemoryMap = P2V(nmmap);
    update_fb(P2V_ADDR(info->FramebufferAddress));    
    __asm__ volatile(
        "mov %0, %%cr3"
            :
            : "r"(kernel_pml4)
            : "memory"
    );
}

void epa_destroy_identity(void) {
    if(!memblock_retired()) panic("epa: memblock not freed");
    ((page_table_t*)P2V((uint64_t)kernel_pml4))->entries[0] = 0;
    __asm__ volatile(
        "mov %0, %%cr3"
            :
            : "r"(kernel_pml4)
            : "memory"
    );
}

static void early_map_page_ro(uint64_t phys_page) {
    uint64_t virt = phys_page + MMIO_OFFSET;
    uint64_t flags = PG_PRESENT | PG_NO_EXEC;
    page_table_t* pdpt = get_or_alloc_next(kernel_pml4, PML4_INDEX(virt), flags);
    page_table_t* pd = get_or_alloc_next(pdpt, PDPT_INDEX(virt), flags);
    page_table_t* pt = get_or_alloc_next(pd, PD_INDEX(virt), flags);
    uint64_t want = phys_page | PT_FLAGS_MASK(flags);
    uint64_t* pte = &pt->entries[PT_INDEX(virt)];
    if(PTE_IS_PRESENT(*pte)) BUG_ON(*pte != want);
    *pte = want;
}

void* epa_early_map(uint64_t phys, uint64_t size) {
    uint64_t start = PAGE_ALIGN(phys);
    uint64_t end = PAGE_ALIGN_UP(phys + size);
    for(uint64_t p = start; p < end; p += PAGE_SIZE) early_map_page_ro(p);
    return (void*)(phys + MMIO_OFFSET);
}

static void early_unmap_page_ro(uint64_t virt) {
    page_table_t* pdpt = get_next(kernel_pml4, PML4_INDEX(virt));
    if(!pdpt) return;
    page_table_t* pd = get_next(pdpt, PDPT_INDEX(virt));
    if(!pd) return;
    page_table_t* pt = get_next(pd, PD_INDEX(virt));
    if(!pt) return;

    uint64_t* pte = &pt->entries[PT_INDEX(virt)];
    if(!PTE_IS_PRESENT(*pte)) return;

    *pte = 0;
    __asm__ volatile("invlpg (%0)" :: "r"(virt) : "memory");
}

void epa_early_unmap(uint64_t virt, uint64_t size) {
    uint64_t start = PAGE_ALIGN(virt);
    uint64_t end = PAGE_ALIGN_UP(virt + size);
    for(uint64_t p = start; p < end; p += PAGE_SIZE) {
        early_unmap_page_ro(p);
    }
}

