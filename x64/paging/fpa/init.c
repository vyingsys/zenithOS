/* SPDX-License-Identifier: GPL-2.0-only */
#include <zos/virt.h>
#include <zos/string.h>
#include <zos/panic.h>
#include <zos/fb.h>
#include <zos/mm/page.h>
#include <zos/mm/buddy.h>
#include <zos/spinlock.h>
#include <zos/compile/limits.h>
#include <zos/bootInfo.h>
#include <zos/paging/pat.h>
#include <zos/paging/mmio.h>
#include <zos/paging/stack.h>
#include <zos/mm/efi_mmap.h>
#include <zos/sys/error.h>
#include "fpa.h"
#include "core.h"
#include "vma.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

static uint64_t reclaimed = 0;

static void reclaim_mem(uint64_t start, uint64_t size) {
    uint64_t start_pfn = PHYS2PFN(start);
    uint64_t size_pfn = PHYS2PFN(size);
    for(uint64_t i = 0; i < size_pfn; i++) {
        page_t* page = pfn_to_page(start_pfn + i);
        page->type = PGTP_RAM;
    }
    buddy_donate(start, start + size);
    reclaimed += size;
}

static void reclaim_parse(const BootInfo* info) {
    efi_mmap_t mmap;
    efi_mmap_init(&mmap, info->MemoryMap, info->MemoryMapSize, info->MemoryMapDescriptorSize);
    for_each_efi_desc(&mmap, desc) {
        uint64_t base = desc->PhysicalStart;
        uint64_t size = desc->NumberOfPages * PAGE_SIZE;
        EFI_MEMORY_TYPE type = desc->Type;
        switch(type) {
            case EfiBootServicesCode:
            case EfiBootServicesData: {
                if(base == 0) {
                    base += PAGE_SIZE;
                    size -= PAGE_SIZE;
                    if(size == 0) break;
                }
                reclaim_mem(base, size);
                break;
            }
            default:
                break;
        }
    }
}

static void build_map(const BootInfo* info) {
    efi_mmap_t mmap;
    efi_mmap_init(&mmap, info->MemoryMap, info->MemoryMapSize, info->MemoryMapDescriptorSize);
    page_attribute_t attr = {0};
    for_each_efi_desc(&mmap, desc) {
        uint64_t base = desc->PhysicalStart;
        uint64_t size = desc->NumberOfPages * PAGE_SIZE;
        EFI_MEMORY_TYPE type = desc->Type;
        switch(type) {
            case EfiBootServicesCode:
            case EfiBootServicesData:
            case EfiConventionalMemory: {
                attr.read = true;
                attr.write = true;
                attr.exec = false;
                attr.user = false;
                attr.global = false;
                attr.cache = CACHE_WB;
                if(pt_map(get_fpa_root(), P2V_ADDR(base), base, size, &attr) < 0) {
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
        panic("fpa: fail on map");
    }
    if(!PTE_IS_PRESENT(get_fpa_root()->pml4->entries[PML4_INDEX(PAGE_OFFSET)])) panic("fpa: could not make hhdm");
}

static void build_kernel_map(const BootInfo* info) {
    extern char _kernel_vma[];
    extern char _kernel_vma_end[];
    extern char _kernel_text[];
    extern char _kernel_text_end[];
    extern char _kernel_rodata[];
    extern char _kernel_rodata_end[];
    extern char _kernel_data[];
    extern char _kernel_data_end[];
    uint64_t kvma = PAGE_ALIGN((uint64_t)_kernel_vma);
    uint64_t kvma_end = PAGE_ALIGN_UP((uint64_t)_kernel_vma_end);
    uint64_t ktext = PAGE_ALIGN((uint64_t)_kernel_text);
    uint64_t ktext_end = PAGE_ALIGN_UP((uint64_t)_kernel_text_end);
    uint64_t krodata = PAGE_ALIGN((uint64_t)_kernel_rodata);
    uint64_t krodata_end = PAGE_ALIGN_UP((uint64_t)_kernel_rodata_end);
    uint64_t kdata = PAGE_ALIGN((uint64_t)_kernel_data);
    uint64_t kdata_end = PAGE_ALIGN_UP((uint64_t)_kernel_data_end);
    uint64_t kernel_size = kvma_end - kvma;
    uint64_t pages_needed = kernel_size / PAGE_SIZE;
    uint64_t pages_loaded = PAGE_ALIGN_UP(info->KernelSize) / PAGE_SIZE;
    if(pages_loaded < pages_needed) {
        panic("early page: mismatch between loaded and linked kernel size");
    }
    page_attribute_t attr = {0};
    attr.read = true;
    attr.cache = CACHE_WB;
    /* .text */
    attr.write = false;
    attr.exec = true;
    if(pt_map(get_fpa_root(), ktext, info->KernelPhysBase + (ktext - kvma), ktext_end - ktext, &attr) < 0) panic("fpa: fail on kernel .text map");
    /* .rodata */
    attr.write = false;
    attr.exec = false;
    if(pt_map(get_fpa_root(), krodata, info->KernelPhysBase + (krodata - kvma), krodata_end - krodata, &attr) < 0) panic("fpa: fail on kernel .rodata map");
    /* .data */
    attr.write = true;
    attr.exec = false;
    if(pt_map(get_fpa_root(), kdata, info->KernelPhysBase + (kdata - kvma), kdata_end - kdata, &attr) < 0) panic("fpa: fail on kernel .data map");
}

#ifdef FPA_SELFTEST
    static void fpa_selftest(void) {
        page_attribute_t attr = {};
        attr.read = true;
        attr.write = true;
        attr.cache = CACHE_WB;
        uint64_t out = 0;
        int ret = 0;
        printf("\n@s[FPA]: [1]");
        {
            void* v = buddy_alloc(0, ZONE_NORMAL);
            if(v == NULL) panic("fpa: selftest failed on alloc");
            uint64_t p = V2P_ADDR(v);
            ret = pt_map(get_fpa_root(), p, p, PAGE_SIZE, &attr);
            if(ret != 0) panic("fpa: selftest failed on map");
            if(!pt_translate(get_fpa_root(), p, &out) || out != p) panic("fpa: selftest failed on translate");
            ret = pt_unmap(get_fpa_root(), p, PAGE_SIZE);
            if(ret != 0) panic("fpa: selftest failed on unmap");
            if(pt_translate(get_fpa_root(), p, &out)) panic("fpa: selftest: page still mapped after unmap");
            buddy_free(v, 0);
        }
        printf("@s [2]");
        {
            uint64_t pages = buddy_available_pages();
            void* v = buddy_alloc(9, ZONE_NORMAL);
            if(v == NULL) panic("fpa: selftest failed on alloc");
            uint64_t p = V2P_ADDR(v);
            if(p & (PAGE_SIZE_2MB - 1)) panic("fpa: selftest: order 9 block not 2MiB aligned");
            ret = pt_map(get_fpa_root(), p, p, PAGE_SIZE_2MB, &attr);
            if(ret != 0) panic("fpa: selftest failed on map");
            if(!pt_translate(get_fpa_root(), p, &out) || out != p) panic("fpa: selftest failed on translate at start of page");
            if(!pt_translate(get_fpa_root(), p + 0x5000, &out) || out != (p + 0x5000)) panic("fpa: selftest failed on translate at offset 0x5000");
            ret = pt_unmap(get_fpa_root(), p + 0x5000, PAGE_SIZE);
            if(ret != 0) panic("fpa: selftest failed on split unmap");
            if(pt_translate(get_fpa_root(), p + 0x5000, &out)) panic("fpa: selftest: page 0x5000 still mapped after split unmap");
            if(!pt_translate(get_fpa_root(), p + 0x1000, &out) || out != (p + 0x1000)) panic("fpa: selftest failed on translate at offset 0x1000 after unmap");
            if(!pt_translate(get_fpa_root(), p + 0x6000, &out) || out != (p + 0x6000)) panic("fpa: selftest failed on translate at offset 0x6000 after unmap");
            ret = pt_unmap(get_fpa_root(), p, PAGE_SIZE_2MB);
            if(ret != 0) panic("fpa: selftest failed on full unmap");
            if(pt_translate(get_fpa_root(), p, &out)) panic("fpa: selftest: 2MiB range still mapped after full unmap");
            buddy_free(v, 9);
            if(buddy_available_pages() != pages) {
                printf("\n@f[FPA]: LEAKED MEMORY! %x vs %x", buddy_available_pages(), pages);
                panic("fpa: selftest leaked memory");
            }
        }
        printf("@s [3]");
        {
            uint64_t pages = buddy_available_pages();
            uint64_t V = (5ULL << 30);
            bool retb = false;
            page_table_t* pdpt = table_from_entry(get_fpa_root()->pml4->entries[0], PT_LEVEL_PML4);
            if(PTE_IS_PRESENT(pdpt->entries[5])) panic("fpa: selftest: 5GiB PD already present");
            void* a = buddy_alloc(0, ZONE_NORMAL);
            void* b = buddy_alloc(2, ZONE_NORMAL);
            ret = pt_map(get_fpa_root(), V + 0x3000, V2P_ADDR(a), PAGE_SIZE, &attr);
            if(ret != 0) panic("fpa: selftest failed on map of a");
            ret = pt_map(get_fpa_root(), V, V2P_ADDR(b), 4 * PAGE_SIZE, &attr);
            if(ret != -EEXIST) {
                printf("\n@f[FPA]: Overlap map failed with ret different from %d -> %d", (int64_t)(-EEXIST), (int64_t)ret);
                panic("fpa: selftest failed on map of b");
            }
            retb = pt_translate(get_fpa_root(), V, &out);
            if(retb != false) panic("fpa: selftest failed on translate of V");
            retb = pt_translate(get_fpa_root(), V + 0x1000, &out);
            if(retb != false) panic("fpa: selftest failed on translate of V + 0x1000");
            retb = pt_translate(get_fpa_root(), V + 0x2000, &out);
            if(retb != false) panic("fpa: selftest failed on translate of V + 0x2000");
            retb = pt_translate(get_fpa_root(), V + 0x3000, &out);
            if(retb == false) panic("fpa: selftest failed on translate due to rollback");
            if(out != V2P_ADDR(a)) panic("fpa: selftest failed on translate of a");
            ret = pt_unmap(get_fpa_root(), V + 0x3000, PAGE_SIZE);
            if(ret != 0) panic("fpa: selftest failed on unmap");
            buddy_free(a, 0);
            buddy_free(b, 2);
            if(buddy_available_pages() != pages) {
                printf("\n@f[FPA]: LEAKED MEMORY! %x vs %x", buddy_available_pages(), pages);
                panic("fpa: selftest leaked memory");
            }
            if(PTE_IS_PRESENT(pdpt->entries[5])) panic("fpa: selftest: 5GiB PD not reclaimed");
        }
        printf("@s [4]");
        {
            uint64_t pages = buddy_available_pages();
            uint64_t V = (6ULL << 30);
            bool retb = false;
            page_table_t* pdpt = table_from_entry(get_fpa_root()->pml4->entries[0], PT_LEVEL_PML4);
            if(PTE_IS_PRESENT(pdpt->entries[6])) panic("fpa: selftest: 6GiB PD already present");
            void* a = buddy_alloc(0, ZONE_NORMAL);
            void* b = buddy_alloc(2, ZONE_NORMAL);
            if(a == NULL || b == NULL) panic("fpa: selftest failed on alloc");
            ret = pt_map(get_fpa_root(), V, V2P_ADDR(a), PAGE_SIZE, &attr);
            if(ret != 0) panic("fpa: selftest failed on map");
            ret = pt_map(get_fpa_root(), V, V2P_ADDR(b), 4 * PAGE_SIZE, &attr);
            if(ret != -EEXIST) {
                printf("\n@f[FPA]: Overlap map failed with ret different from %d -> %d", (int64_t)(-EEXIST), (int64_t)ret);
                panic("fpa: selftest failed on map of b");
            }
            retb = pt_translate(get_fpa_root(), V, &out);
            if(!retb || out != V2P_ADDR(a)) panic("fpa: selftest: V lost its original mapping");
            retb = pt_translate(get_fpa_root(), V + 0x1000, &out);
            if(retb != false) panic("fpa: selftest failed on translate of V + 0x1000");
            ret = pt_unmap(get_fpa_root(), V, PAGE_SIZE);
            if(ret != 0) panic("fpa: selftest failed on unmap");
            if(PTE_IS_PRESENT(pdpt->entries[6])) panic("fpa: selftest: 6GiB PD not reclaimed");
            buddy_free(a, 0);
            buddy_free(b, 2);
            if(buddy_available_pages() != pages) {
                printf("\n@f[FPA]: LEAKED MEMORY! %x vs %x", buddy_available_pages(), pages);
                panic("fpa: selftest leaked memory");
            }
        }
        printf("@s [5]");
        {
            uint64_t pages = buddy_available_pages();
            uint64_t V = 0xFFFFFFF000000000;
            bool retb = false;
            ret = pt_map(get_fpa_root(), V, 0, PAGE_SIZE, &attr);
            if(ret != 0) panic("fpa: selftest failed on map");
            ret = pt_unmap(get_fpa_root(), V, PAGE_SIZE);
            if(ret != 0) panic("fpa: selftest failed on unmap");
            ret = pt_map(get_fpa_root(), V, 0, PAGE_SIZE_1G, &attr);
            if(ret != 0) panic("fpa: selftest failed on 1G map");
            retb = pt_translate(get_fpa_root(), V, &out);
            if(!retb) panic("fpa: selftest failed on translate of V");
            if(out != 0) {
                printf("\n@f[FPA]: SELFTEST FAILED! WRONG OUT: %x", out);
                panic("fpa: selftest failed on translate of V: wrong out");
            }
            retb = pt_translate(get_fpa_root(), V + PAGE_SIZE_1G - 1, &out);
            if(!retb) panic("fpa: selftest failed on translate of V + 1G - 1");
            if(out != PAGE_SIZE_1G - 1) {
                printf("\n@f[FPA]: SELFTEST FAILED! WRONG OUT: %x", out);
                panic("fpa: selftest failed on translate of V + 1G - 1: wrong out");
            }
            ret = pt_unmap(get_fpa_root(), V, PAGE_SIZE_1G);
            if(ret != 0) panic("fpa: selftest failed on clean up unmap");
            if(buddy_available_pages() != pages - 1) {
                printf("\n@f[FPA]: LEAKED MEMORY! %x vs %x", buddy_available_pages(), pages);
                panic("fpa: selftest leaked memory");
            }
        }
        printf("\n@s[FPA]: Selftest passed");
    }
#endif

bool fpa_takeover(const BootInfo* info) {
    spin_init(&get_fpa_root()->lock);
    uint64_t old_pml4;
    __asm__ volatile("mov %%cr3, %0" : "=r"(old_pml4) :: "memory");
    void* pml4_new_virt = buddy_alloc(0, ZONE_DMA32);
    if(pml4_new_virt == NULL) {
        printf("\n@f[FPA]: Could not allocate new PML4!");
        panic("fpa: pml4 allocation failed");
    }
    memset(pml4_new_virt, 0, PAGE_SIZE);
    page_table_t* pml4 = (page_table_t*)pml4_new_virt;
    get_fpa_root()->pml4 = pml4; /* le funzioni del core, quindi `pt_*`, possono essere utilizzate da questo punto in poi */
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
    uint64_t pml4_phys = V2P_ADDR(pml4);
    __asm__ volatile("mov %0, %%cr3" :: "r"(pml4_phys) : "memory");
    reclaim_parse(info);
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
    if(stack_guard_init() < 0) return false;
    #ifdef FPA_SELFTEST
        fpa_selftest();
    #endif
    printf("\n@s[FPA]: Initiliased | Reclaimed: %x pages", reclaimed / PAGE_SIZE);
    return true;
}
