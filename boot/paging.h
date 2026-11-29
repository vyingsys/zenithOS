/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef PAGING_H
#define PAGING_H

#include <efi.h>

#define TABLE_PTR_MASK 0x000FFFFFFFFFF000ULL

#define PTE_PRESENT (1ULL << 0)
#define PTE_RW      (1ULL << 1)
#define PTE_US      (1ULL << 2)
#define PTE_PS      (1ULL << 7)
#define PTE_NX      (1ULL << 63)

#define PAGE_SIZE_4K 0x1000ULL
#define PAGE_SIZE_2M 0x200000ULL
#define PAGE_SIZE_1G 0x40000000ULL

EFI_STATUS MapPage(UINT64* pml4, UINT64 vaddr, UINT64 paddr, UINT64 flags);
EFI_STATUS Map2M(UINT64* pml4, UINT64 vaddr, UINT64 paddr, UINT64 flags);
EFI_STATUS MapRange(UINT64* pml4, UINT64 start, UINT64 end, UINT64 flags);

#endif