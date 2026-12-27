/* SPDX-License-Identifier: GPL-2.0-only */
#include <efi/efiTypes.h>
#include <zos/bootInfo.h>
#include <zos/fb.h>
#include <zos/compile/limits.h>
#include <zos/string.h>
#include <zos/memblock.h>
#include <zos/mm/efi_mmap.h>
#include <zos/virt.h>
#include <zos/panic.h>
#include <stdint.h>
#include <stdbool.h>

#define REGION_MAX_NAME_SIZE 24U
typedef struct {
    uint64_t phys_start;
    uint64_t size;
    char name[REGION_MAX_NAME_SIZE];
} memblock_region_t;

#define INIT_MEMBLOCK_REGIONS 128U
#define INIT_MEMBLOCK_MEMORY_REGIONS INIT_MEMBLOCK_REGIONS
typedef struct {
    memblock_region_t* regions;
    uint32_t used_entries;
    uint32_t capacity;
} memblock_range_t;

typedef struct {
    memblock_range_t memory;
    memblock_range_t reserved;
    uint64_t max_pfn;
} memblock_t;

static bool memblock_freed = false;

static memblock_region_t g_bs_regions[INIT_MEMBLOCK_MEMORY_REGIONS];
static memblock_region_t g_rsv_regions[0x20];
static memblock_t g_memblock = {
    .memory = {
        .regions = g_bs_regions,
        .capacity = INIT_MEMBLOCK_MEMORY_REGIONS
    },
    .reserved = {
        .regions = g_rsv_regions,
        .capacity = 0x20
    }
};

uint64_t memblock_get_max_pfn(void) {
    if(memblock_freed == true) {
        printf("\n@w[MEM]: Warn - Called `memblock_get_max_pfn` after `memblock_free_all`, data may be @acorrupted.");
    }
    return g_memblock.max_pfn;
}

uint64_t memblock_get_total_memory(void) {
    memblock_range_t* memory = &g_memblock.memory;
    uint64_t total = 0;
    for(uint32_t i = 0; i < memory->used_entries; i++) {
        total += memory->regions[i].size;
    }
    return total;
}

static uint64_t clamp_exclude(uint64_t cursor, uint64_t size, uint64_t exclude_start, uint64_t exclude_size) {
    if(exclude_size != 0 && cursor < exclude_start + exclude_size && exclude_start < cursor + size) {
        return exclude_start + exclude_size;
    }
    return cursor;
}

static bool _find_free_region(uint64_t size, uint64_t exclude_start, uint64_t exclude_size, uint64_t* out_cursor) {
    memblock_range_t* memory = &g_memblock.memory;
    memblock_range_t* reserved = &g_memblock.reserved;

    for(uint32_t i = 0; i < memory->used_entries; i++) {
        if(memory->regions[i].size < size) continue;
        uint64_t cursor = memory->regions[i].phys_start;
        uint64_t cursor_end = cursor + memory->regions[i].size;

        cursor = clamp_exclude(cursor, size, exclude_start, exclude_size);
        for(uint32_t l = 0; l < reserved->used_entries; l++) {
            cursor = clamp_exclude(cursor, size, exclude_start, exclude_size);
            uint64_t rsv_start = reserved->regions[l].phys_start;
            uint64_t rsv_end = rsv_start + reserved->regions[l].size;
            if(rsv_end <= cursor) continue;
            if(rsv_start >= cursor + size) break;
            cursor = rsv_end;
        }
        cursor = clamp_exclude(cursor, size, exclude_start, exclude_size);
        if(cursor + size <= cursor_end) {
            *out_cursor = cursor;
            return false;
        }
    }
    return true;
}

static void reserved_resize(uint64_t exclude_start, uint64_t exclude_size) {
    memblock_range_t* range = &g_memblock.reserved;
    uint32_t new_capacity = range->capacity == 0 ? INIT_MEMBLOCK_REGIONS : range->capacity * 2;
    uint64_t size = new_capacity * sizeof(memblock_region_t);
    size = PAGE_ALIGN_UP(size);
    uint64_t cursor = 0;
    if(_find_free_region(size, exclude_start, exclude_size, &cursor)) panic("memblock: couldn't resize");
    memblock_region_t* new_regions = (memblock_region_t*)cursor;
    for(uint32_t k = 0; k < range->used_entries; k++) {
        new_regions[k] = range->regions[k];
    }
    uint32_t entry = 0;
    while(entry < range->used_entries && new_regions[entry].phys_start < cursor) {
        entry++;
    }
    for(int64_t k = range->used_entries - 1; k >= (int64_t)entry; k--) {
        new_regions[k + 1] = new_regions[k];
    }
    new_regions[entry].phys_start = cursor;
    new_regions[entry].size = size;
    strncpy(new_regions[entry].name, "rsv array", REGION_MAX_NAME_SIZE);
    new_regions[entry].name[REGION_MAX_NAME_SIZE - 1] = '\0';
    range->used_entries++;
    range->regions = (memblock_region_t*)cursor;
    range->capacity = new_capacity;
}

static void memory_resize(void) {
    memblock_range_t* range = &g_memblock.memory;
    memblock_range_t* rsv = &g_memblock.reserved;
    if(rsv->used_entries == rsv->capacity) {
        reserved_resize(0, 0);
    }
    uint32_t new_capacity = range->capacity == 0 ? INIT_MEMBLOCK_REGIONS : range->capacity * 2;
    uint64_t size = new_capacity * sizeof(memblock_region_t);
    size = PAGE_ALIGN_UP(size);
    uint64_t cursor = 0;
    if(_find_free_region(size, 0, 0, &cursor)) panic("memblock: couldn't resize");
    memblock_region_t* new_regions = (memblock_region_t*)cursor;
    for(uint32_t k = 0; k < range->used_entries; k++) {
        new_regions[k] = range->regions[k];
    }
    range->regions = (memblock_region_t*)cursor;
    range->capacity = new_capacity;
    memblock_reserve(cursor, size, "mem array");
}

static void region_insert_sorted(memblock_range_t* range, uint64_t phys_start, uint64_t size, const char* name) {
    if(range->used_entries >= range->capacity) panic("mem: full array / no slack");
    uint32_t entry = 0;
    while(entry < range->used_entries && range->regions[entry].phys_start < phys_start) {
        entry++;
    }
    if(range->used_entries != 0) {
        for(int64_t i = range->used_entries - 1; i >= (int64_t)entry; i--) {
            range->regions[i + 1] = range->regions[i];
        }
    }
    range->regions[entry].phys_start = phys_start;
    range->regions[entry].size = size;
    strncpy(range->regions[entry].name, name, REGION_MAX_NAME_SIZE);
    range->regions[entry].name[REGION_MAX_NAME_SIZE - 1] = '\0';
    range->used_entries++;
}

static void add_memory_region(uint64_t phys_start, uint64_t size, const char* name) {
    memblock_range_t* range = &g_memblock.memory;
    uint32_t entry = 0;
    while(entry < range->used_entries && range->regions[entry].phys_start < phys_start) {
        entry++;
    }
    uint8_t has_prev = (entry > 0) ? 1 : 0;
    uint8_t has_next = (entry < range->used_entries) ? 1 : 0;
    
    memblock_region_t* prev = (has_prev) ? &range->regions[entry - 1] : NULL;
    uint8_t merge_left = (has_prev && (prev->phys_start + prev->size == phys_start)) ? 1 : 0;
    memblock_region_t* next = &range->regions[entry];
    uint8_t merge_right = (has_next && (phys_start + size == next->phys_start)) ? 1 : 0;

    if(merge_left && merge_right) {
        prev->size = prev->size + size + next->size;
        for(int64_t i = entry; i < (int64_t)(range->used_entries - 1); i++) {
            range->regions[i] = range->regions[i + 1];
        }
        range->used_entries--;
    } else if(merge_left) {
        prev->size += size;
    } else if(merge_right) {
        next->size += size;
        next->phys_start = phys_start;
    } else {
        if(range->used_entries == range->capacity) memory_resize();
        region_insert_sorted(range, phys_start, size, name);
    }
}

void memblock_reserve(uint64_t phys_start, uint64_t size, const char* name) {
    if(memblock_freed == true) {
        printf("\n@f[MEM]: Fatal - Called `memblock_reserve` after `memblock_free_all`. @aAborting call.");
        return;
    }
    uint64_t a_end = phys_start + size;
    memblock_range_t* reserved = &g_memblock.reserved;
    for(uint32_t i = 0; i < reserved->used_entries; i++) {
        uint64_t b_base = reserved->regions[i].phys_start;
        uint64_t b_end = b_base + reserved->regions[i].size;
        if((phys_start < b_end) && (b_base < a_end)) panic("memblock: overlapping region");
    }
    if(reserved->used_entries == reserved->capacity) reserved_resize(phys_start, size);
    region_insert_sorted(&g_memblock.reserved, phys_start, size, name);
}

static void memblock_add_from_efi(BootInfo* info) {
    if(memblock_freed == true) {
        printf("\n@f[MEM]: Fatal - Called `memblock_add_from_efi` after `memblock_free_all`. @aAborting call.");
        return;
    }
    efi_mmap_t mmap;
    uint64_t highest_addr = 0;
    efi_mmap_init(&mmap, info->MemoryMap, info->MemoryMapSize, info->MemoryMapDescriptorSize);
    for_each_efi_desc(&mmap, desc) {
        uint64_t base = desc->PhysicalStart;
        uint64_t size = desc->NumberOfPages * 4096;
        uint64_t region = base + size;
        switch(desc->Type) {
            case EfiConventionalMemory:
            case EfiLoaderCode:
            case EfiLoaderData:
            case EfiBootServicesCode:
            case EfiBootServicesData:
            case EfiRuntimeServicesCode:
            case EfiRuntimeServicesData:
            case EfiACPIReclaimMemory:
            case EfiACPIMemoryNVS:
                if(region > highest_addr) highest_addr = region;
                break;
            default:
                break;
        }
        if(desc->Type == EfiConventionalMemory) {
            add_memory_region(base, size, "RAM");
        }
    }
    if(info->MaxRamAddr != highest_addr) printf("\n@w[MEM]: Mismatch between alleged highest address and calculated address: %x != %x",
        info->MaxRamAddr, highest_addr);
    g_memblock.max_pfn = highest_addr / PAGE_SIZE;
}

uint64_t memblock_alloc(uint64_t size, const char* name) {
    if(memblock_freed == true) {
        printf("\n@f[MEM]: Fatal - Called `memblock_alloc` after `memblock_free_all`. @aAborting call.");
        panic("memblock: code incoherency");
    }
    size = PAGE_ALIGN_UP(size);

    uint64_t addr = 0;
    if(g_memblock.reserved.used_entries == g_memblock.reserved.capacity) {
        reserved_resize(0, 0);
    }
    if(_find_free_region(size, 0, 0, &addr)) {
        printf("\n@f[MEM]: Could not find free region with size %x. Name: %s", size, name);
        panic("memblock: out of memory");
    }
    memblock_reserve(addr, size, name);
    return addr;
}

#ifdef VERBOSE_MEMBLOCK_OUTPUT
    static void memblock_check_sanity(void) {
        if(memblock_freed == true) {
            printf("\n@f[MEM]: Fatal - Called `memblock_sanity_check` after `memblock_free_all`. @aAborting call.");
            return;
        }
        memblock_range_t* r = &g_memblock.reserved;
        for(uint32_t i = 0; i < r->used_entries; i++) {
            for(uint32_t j = i + 1; j < r->used_entries; j++) {
                uint64_t a_start = r->regions[i].phys_start;
                uint64_t a_end = a_start + r->regions[i].size;
                uint64_t b_start = r->regions[j].phys_start;
                uint64_t b_end = b_start + r->regions[j].size;

                if((a_start < b_end) && (b_start < a_end)) {
                    printf("\n@a[MEM]: SANITY FAIL - overlap between '%s' and '%s'",
                            r->regions[i].name, r->regions[j].name);
                }
            }
        }
        r = &g_memblock.memory;
        for(uint32_t i = 0; i < r->used_entries; i++) {
            for(uint32_t j = i + 1; j < r->used_entries; j++) {
                uint64_t a_start = r->regions[i].phys_start;
                uint64_t a_end = a_start + r->regions[i].size;
                uint64_t b_start = r->regions[j].phys_start;
                uint64_t b_end = b_start + r->regions[j].size;

                if((a_start < b_end) && (b_start < a_end)) {
                    printf("\n@a[MEM]: SANITY FAIL - overlap between %x + %x and %x + %x",
                            r->regions[i].phys_start, r->regions[i].size,
                            r->regions[j].phys_start, r->regions[j].size);
                }
            }
        }
    }

    void memblock_dump(void) {
        if(memblock_freed == true) {
            printf("\n@f[MEM]: Fatal - Called `memblock_dump` after `memblock_free_all`. @aAborting call.");
            return;
        }
        printf("\n@i[MEM]: Dumping info..");
        printf("\n@i -> Address (memory): %x", g_memblock.memory.regions);
        printf("\n@i -> Used entries (memory): %d", g_memblock.memory.used_entries);
        printf("\n@i  -> Capacity (memory): %d", g_memblock.memory.capacity);
        printf("\n@i -> Address (reserved): %x", g_memblock.reserved.regions);
        printf("\n@i -> Used entries (reserved): %d", g_memblock.reserved.used_entries);
        printf("\n@i  -> Capacity (reserved): %d", g_memblock.reserved.capacity);
        printf("\n@i -> Max PFN: %x", g_memblock.max_pfn);
        memblock_check_sanity();
    }
#endif

static bool initialised = false;
void setup_memblock(BootInfo* info) {
    if(initialised == true || memblock_freed == true) return;
    memblock_reserve(0x0, 0x100000, "smp rsv");
    memblock_reserve((uint64_t)info, sizeof(BootInfo), "bootInfo");
    memblock_add_from_efi(info);
    memblock_reserve(info->KernelPhysBase, info->KernelSize, "kernel image");
    memblock_reserve(info->FramebufferAddress, info->FramebufferHeight * info->FramebufferPitch * (info->FramebufferBpp / 8U), "framebuffer");
    memblock_reserve((uint64_t)info->MemoryMap, info->MemoryMapSize, "efi memmap");
    #ifdef VERBOSE_MEMBLOCK_OUTPUT
        memblock_dump();
    #endif
    initialised = true;
}

void memblock_align_state(memblock_range_cb cb, void* ctx) {
    if(!initialised) panic("memblock: called `memblock_align_state` before initialising memblock");
    if(memblock_freed == true) panic("memblock: called `memblock_align_state` after retirement");
    memblock_range_t* reserved = &g_memblock.reserved;
    for(uint32_t i = 0; i < reserved->used_entries; i++) {
        if(strcmp(reserved->regions[i].name, "rsv array") == 0 || strcmp(reserved->regions[i].name, "mem array") == 0) continue;
        uint64_t mem_start = reserved->regions[i].phys_start;
        uint64_t mem_size = reserved->regions[i].size;
        cb(mem_start, mem_size, ctx);
    }
}

void memblock_free_all(memblock_range_cb cb, void* ctx) {
    if(!initialised) panic("memblock: called `memblock_free_all` before initialising memblock");
    if(memblock_freed == true) panic("memblock: called `memblock_free_all` after retirement");
    memblock_range_t* memory = &g_memblock.memory;
    memblock_range_t* reserved = &g_memblock.reserved;
    uint32_t j = 0;
    for(uint32_t i = 0; i < memory->used_entries; i++) {
        uint64_t mem_start = memory->regions[i].phys_start;
        uint64_t mem_end = mem_start + memory->regions[i].size;
        uint64_t cursor = mem_start;
        while(j < reserved->used_entries && reserved->regions[j].phys_start < mem_end) {
            uint64_t rsv_start = reserved->regions[j].phys_start;
            uint64_t rsv_end = rsv_start + reserved->regions[j].size;
            if(rsv_end <= cursor) {
                j++;
                continue;
            }
            if(rsv_start > cursor) {
                uint64_t gap_size = rsv_start - cursor;
                cb(cursor, gap_size, ctx);
            }
            cursor = rsv_end;
            if(rsv_end <= mem_end) {
                j++;
            } else break;
        }
        if(cursor < mem_end) {
            cb(cursor, mem_end - cursor, ctx);
        }
    }
    for(uint32_t k = 0; k < reserved->used_entries; k++) {
        memblock_region_t* r = &reserved->regions[k];
        if(strcmp(r->name, "rsv array") == 0 || strcmp(r->name, "mem array") == 0) {
            cb(r->phys_start, r->size, ctx);
        }
    }
    memblock_freed = true;
}

bool memblock_retired(void) {
    return memblock_freed;
}
