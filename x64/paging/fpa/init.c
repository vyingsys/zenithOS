// SPDX-License-Identifier: GPL-2.0-only
#include <zos/virt.h>
#include <zos/string.h>
#include <zos/panic.h>
#include <zos/fb.h>
#include <zos/mm/buddy.h>
#include <zos/spinlock.h>
#include <zos/compile/limits.h>
#include <zos/bootInfo.h>
#include <zos/paging/pat.h>
#include <zos/mm/efi_mmap.h>
#include "fpa.h"
#include "core.h"
#include "vma.h"
#include "mmio.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

static void build_map(BootInfo* info) {
    efi_mmap_t mmap;
    efi_mmap_init(&mmap, info->MemoryMap, info->MemoryMapSize, info->MemoryMapDescriptorSize);
    page_attribute_t attr = {0};
    for_each_efi_desc(&mmap, desc) {
        uint64_t base = desc->PhysicalStart;
        uint64_t size = desc->NumberOfPages * 4096;
        EFI_MEMORY_TYPE type = desc->Type;
        switch(type) {
            case EfiConventionalMemory: {
                attr.read = true;
                attr.write = true;
                attr.exec = false;
                attr.user = false;
                attr.global = false;
                attr.cache = CACHE_WB;
                if(pt_map(get_fpa_root(), P2V_ADDR(base), base, size, &attr) < 0) {
                    printf("@f1st");
                    panic("fpa: fail on map");
                }
                break;
            }
            default:
                break;
        }
    }
    uint64_t fb_4kb = PAGE_ALIGN(info->FramebufferAddress);
    uint64_t fb_end = PAGE_ALIGN_UP(info->FramebufferAddress + info->FramebufferSize);
    attr.read = true;
    attr.write = true;
    attr.exec = false;
    attr.user = false;
    attr.global = false;
    attr.cache = CACHE_WC;
    if(pt_map(get_fpa_root(), P2V_ADDR(fb_4kb), fb_4kb, fb_end - fb_4kb, &attr) < 0) {
        printf("@f2nd");
        panic("fpa: fail on map");
    }
    if(!PTE_IS_PRESENT(get_fpa_root()->pml4->entries[PML4_INDEX(PAGE_OFFSET)])) panic("fpa: could not make hhdm");
}

static void build_kernel_map(BootInfo* info) {
    extern char _kernel_vma[];
    extern char _kernel_vma_end[];
    uint64_t kvma = PAGE_ALIGN((uint64_t)_kernel_vma);
    uint64_t kvma_end = PAGE_ALIGN_UP((uint64_t)_kernel_vma_end);
    uint64_t kernel_size = kvma_end - kvma;
	uint64_t pages_needed = kernel_size / PAGE_SIZE;
	uint64_t pages_loaded = PAGE_ALIGN_UP(info->KernelSize) / PAGE_SIZE;
	if(pages_loaded < pages_needed) {
		panic("early page: mismatch between loaded and linked kernel size");
	}
    page_attribute_t attr = {0};
    attr.read = true;
    attr.write = true;
    attr.exec = true;
    attr.user = false;
    attr.global = false;
    attr.cache = CACHE_WB;
    if(pt_map(get_fpa_root(), kvma, info->KernelPhysBase, kernel_size, &attr) < 0) panic("fpa: fail on map");
}

bool fpa_takeover(BootInfo* info) {
    spin_init(&get_fpa_root()->lock);
    uint64_t old_pml4;
    __asm__ volatile("mov %%cr3, %0" : "=r"(old_pml4) :: "memory");

    page_table_t* pml4 = alloc_table();
    if(pml4 == NULL) {
        printf("\n@f[FPA]: Could not allocate new PML4!");
        panic("fpa: pml4 allocation failed");
    }
    get_fpa_root()->pml4 = pml4;
    build_kernel_map(info);
    build_map(info);
    for(uint32_t i = 256; i < 512; i++) {
        if(PTE_IS_PRESENT(pml4->entries[i])) continue;
        page_table_t* table = alloc_table();
        if(table == NULL) {
            printf("\n@f[FPA]: Could not build upper PML4E entries. Entry: %x", i);
            return false;
        }
        pml4->entries[i] = V2P_ADDR(table) | PG_PRESENT | PG_WRITABLE;
    }
    printf("\n@s[FPA]: Built upper PML4E entries!");
    printf("\n@s[FPA]: Built new map! Switching!");
    uint64_t pml4_phys = V2P_ADDR(pml4);
    __asm__ volatile("mov %0, %%cr3" :: "r"(pml4_phys) : "memory");
    printf("\n@s[FPA]: SWITCHED!");
    page_table_t* ex_pml4 = (page_table_t*)P2V_ADDR(old_pml4 & PTE_ADDR_MASK);
    for(uint64_t i = 0; i < 512; i++) {
        if(PTE_IS_PRESENT(ex_pml4->entries[i])) {
            page_table_t* pdpt = table_from_entry(ex_pml4->entries[i], PT_LEVEL_PML4);
            for(uint64_t j = 0; j < 512; j++) {
                if(PTE_IS_PRESENT(pdpt->entries[j])) {
                    if(pdpt->entries[j] & PG_SIZE) {
                        continue;
                    }
                    page_table_t* pd = table_from_entry(pdpt->entries[j], PT_LEVEL_PDPT);
                    for(uint64_t k = 0; k < 512; k++) {
                        if(PTE_IS_PRESENT(pd->entries[k])) {
                            if(pd->entries[k] & PG_SIZE) {
                                continue;
                            }
                            uint64_t pt_phys = entry_addr(pd->entries[k], PT_LEVEL_PD, false);
                            buddy_donate(pt_phys, pt_phys + PAGE_SIZE);
                        }
                    }
                    uint64_t pd_phys = entry_addr(pdpt->entries[j], PT_LEVEL_PDPT, false);
                    buddy_donate(pd_phys, pd_phys + PAGE_SIZE);
                }
            }
            uint64_t pdpt_phys = entry_addr(ex_pml4->entries[i], PT_LEVEL_PML4, false);
            buddy_donate(pdpt_phys, pdpt_phys + PAGE_SIZE);
        }
    }
    buddy_donate((old_pml4 & PTE_ADDR_MASK), (old_pml4 & PTE_ADDR_MASK) + PAGE_SIZE);
    if(vma_init() < 0) return false;
    if(mmio_init() < 0) return false;
    return true;
}