/* SPDX-License-Identifier: GPL-2.0-only */
#include <zos/mm/page.h>
#include <zos/mm/efi_mmap.h>
#include <zos/panic.h>
#include <zos/fb.h>
#include <zos/memblock.h>
#include <zos/string.h>
#include <zos/virt.h>
#include <zos/bootInfo.h>
#include <zos/compile/limits.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

page_t* g_page_arr = NULL;
static uint64_t max_pfn = 0;

uint64_t get_max_pfn(void) {
    return max_pfn;
}

/* Uses physical addresses */
static void set_range_page_flags(uint64_t start, uint64_t end, uint64_t flags) {
    uint64_t start_pfn = PHYS2PFN(start);
    uint64_t end_pfn = (PHYS2PFN(end) < max_pfn) ? PHYS2PFN(PAGE_ALIGN_UP(end)) : max_pfn;
    if(start_pfn >= max_pfn || start_pfn == end_pfn) return;
    for(uint64_t i = start_pfn; i < end_pfn; i++) {
        g_page_arr[i].flags = flags;
    }
}

static void set_range_page_type(uint64_t start, uint64_t end, page_type_t type) {
    uint64_t start_pfn = PHYS2PFN(start);
    uint64_t end_pfn = (PHYS2PFN(end) < max_pfn) ? PHYS2PFN(PAGE_ALIGN_UP(end)) : max_pfn;
    if(start_pfn >= max_pfn || start_pfn >= end_pfn) return;
    for(uint64_t i = start_pfn; i < end_pfn; i++) {
        g_page_arr[i].type = type;
    }
}

static void set_range_page(uint64_t start, uint64_t end, page_type_t type, uint64_t flags) {
    set_range_page_flags(start, end, flags);
    set_range_page_type(start, end, type);
}

/* Some machines may have an huge max_pfn, thus panic is to be
 * expected at boot. Will be fixed with SPARSEMEM-type of array. */
static void allocate_array(void) {
    max_pfn = memblock_get_max_pfn();
    uint64_t size = max_pfn * sizeof(page_t);
    page_t* arr = (page_t*)P2V(memblock_alloc(size, "PageMetadata"));
    memset(arr, 0, size);
    for(uint64_t i = 0; i < max_pfn; i++) {
        page_t* page = &arr[i];
        page->flags = PAGE_UNDESCRIBED_SET;
        page->type = PGTP_UNDESCRIBED;
    }
    g_page_arr = arr;
}

static void align_array(BootInfo* info) {
    efi_mmap_t mmap;
    efi_mmap_init(&mmap, info->MemoryMap, info->MemoryMapSize, info->MemoryMapDescriptorSize);
    for_each_efi_desc(&mmap, desc) {
        uint64_t base = desc->PhysicalStart;
        uint64_t size = desc->NumberOfPages * 4096;
        EFI_MEMORY_TYPE type = desc->Type;
        uint64_t page_flags = PGFL_RESERVED;
        page_type_t page_type = PGTP_UNDEFINED;
        switch(type) {
            case EfiConventionalMemory: {
                if(PHYS2PFN(base + size) > max_pfn) panic("metadata: incoherency");
                page_flags = 0;
                page_type = PGTP_RAM;
                break;
            }
            case EfiPersistentMemory: /* fallthrough */
            case EfiUnusableMemory: /* fallthrough */
            case EfiACPIMemoryNVS: /* fallthrough */
            case EfiPalCode: {
                page_type = PGTP_EFI_RESERVED;
                break;
            }
            case EfiMemoryMappedIO: {
                page_type = PGTP_MMIO;
                break;
            }
            default: {
                page_type = PGTP_RESERVED;
                break;
            }
        }
        set_range_page(base, base + size, page_type, page_flags);
    }
    set_range_page(info->KernelPhysBase, PAGE_ALIGN_UP(info->KernelPhysBase + info->KernelSize), PGTP_RESERVED, PGFL_RESERVED);
}

static void align_cb(uint64_t phys_start, uint64_t size, void* ctx) {
    (void)ctx;
    set_range_page_flags(phys_start, phys_start + size, PGFL_RESERVED);
}

void metadata_init(BootInfo* info) {
    allocate_array();
    align_array(info);
    memblock_align_state(align_cb, NULL);
    uint64_t undefined = 0;
    uint64_t undescribed = 0;
    uint64_t ram = 0;
    uint64_t mmio = 0;
    uint64_t efi_reserved = 0;
    uint64_t reserved = 0;
    for(uint64_t i = 0; i < max_pfn; i++) {
        page_t* page = pfn_to_page(i);
        switch (page->type) {
            case PGTP_UNDEFINED: {
                undefined++;
                break;
            }
            case PGTP_UNDESCRIBED: {
                undescribed++;
                break;
            }
            case PGTP_RAM: {
                ram++;
                break;
            }
            case PGTP_MMIO: {
                mmio++;
                break;
            }
            case PGTP_EFI_RESERVED: {
                efi_reserved++;
                break;
            }
            case PGTP_RESERVED: {
                reserved++;
                break;
            }
        }
    }
    printf("\n[Metadata]:\n @fUNDEFINED: %x\n @dUNDESCRIBED: %x\n @sRAM: %x\n @wMMIO: %x\n @iEFI RESERVED: %x\n @iRESERVED: %x", undefined, undescribed, ram, mmio, efi_reserved, reserved);
    printf("\n[Metadata]: sum of found types: %x", undescribed + undefined + ram + mmio + efi_reserved + reserved);
    printf("\n[Metadata]: max_pfn = %x", max_pfn);
}
