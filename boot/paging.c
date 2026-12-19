/* SPDX-License-Identifier: GPL-2.0-only */
#include <efi.h>
#include <efilib.h>
#include "paging.h"

static UINT64* GetOrCreateTable(UINT64* table, UINT16 idx) {
    EFI_STATUS Status;
    if(!(table[idx] & 1)) {
        UINT64* new_table = NULL;
        Status = uefi_call_wrapper(BS->AllocatePages, 4, AllocateAnyPages, EfiLoaderData, 1, (EFI_PHYSICAL_ADDRESS*)&new_table);
        if(EFI_ERROR(Status)) {
            return NULL;
        }
        SetMem(new_table, 4096, 0);
        table[idx] = (UINT64)new_table | 0x3;
    }
    if(table[idx] & (1 << 7)) return NULL;
    return (UINT64*)(table[idx] & TABLE_PTR_MASK);
}

EFI_STATUS MapPage(UINT64* pml4, UINT64 vaddr, UINT64 paddr, UINT64 flags) {
    UINT16 pml4_idx = (vaddr >> 39) & 0x1FF;
    UINT16 pdpt_idx = (vaddr >> 30) & 0x1FF;
    UINT16 pd_idx   = (vaddr >> 21) & 0x1FF;
    UINT16 pt_idx   = (vaddr >> 12) & 0x1FF;

    UINT64* pdpt = GetOrCreateTable(pml4, pml4_idx);
    if(pdpt == NULL) {
        return EFI_OUT_OF_RESOURCES;
    }
    UINT64* pd = GetOrCreateTable(pdpt, pdpt_idx);
    if(pd == NULL) {
        return EFI_OUT_OF_RESOURCES;
    }
    UINT64* pt = GetOrCreateTable(pd, pd_idx);
    if(pt == NULL) {
        return EFI_OUT_OF_RESOURCES;
    }
    pt[pt_idx] = (paddr & ~0xFFFULL) | flags;
    return EFI_SUCCESS;
}

EFI_STATUS Map2M(UINT64* pml4, UINT64 vaddr, UINT64 paddr, UINT64 flags) {
    UINT16 pml4_idx = (vaddr >> 39) & 0x1FF;
    UINT16 pdpt_idx = (vaddr >> 30) & 0x1FF;
    UINT16 pd_idx   = (vaddr >> 21) & 0x1FF;

    UINT64* pdpt = GetOrCreateTable(pml4, pml4_idx);
    if(pdpt == NULL) {
        return EFI_OUT_OF_RESOURCES;
    }
    UINT64* pd = GetOrCreateTable(pdpt, pdpt_idx);
    if(pd == NULL) {
        return EFI_OUT_OF_RESOURCES;
    }
    if((pd[pd_idx] & 1) && pd[pd_idx] != ((paddr & ~0x1FFFFFULL) | flags)) {
        return EFI_UNSUPPORTED;
    }
    pd[pd_idx] = (paddr & ~0x1FFFFFULL) | flags;
    return EFI_SUCCESS;
}

EFI_STATUS MapRange(UINT64* pml4, UINT64 start, UINT64 end, UINT64 flags) {
    if(end <= start) return EFI_UNSUPPORTED;
    start = start & ~0x1FFFFFULL;
    if(end + 0x1FFFFFULL < end) return EFI_UNSUPPORTED;
    end = (end + 0x1FFFFFULL) & ~0x1FFFFFULL;
    for(UINT64 i = start; i < end; i += 0x200000) {
        if(EFI_ERROR(Map2M(pml4, i, i, flags))) {
            return EFI_OUT_OF_RESOURCES;
        }
    }
    return EFI_SUCCESS;
}
