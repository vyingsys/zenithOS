/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef EFI_KERNEL_MEMORY_MAP_H
#define EFI_KERNEL_MEMORY_MAP_H

#include <stdint.h>
#include <efi/efiTypes.h>

typedef struct {
    void* mmap;
    uint64_t size; // In bytes
    uint64_t desc_size;
} efi_mmap_t;

void efi_mmap_init(efi_mmap_t* m, void* raw, uint64_t size, uint64_t desc_size);

#define for_each_efi_desc(m, md) \
    for(EFI_MEMORY_DESCRIPTOR* md = (EFI_MEMORY_DESCRIPTOR*)(m)->mmap; \
         (m)->mmap != NULL && (uint8_t*)(md) + (m)->desc_size <= (uint8_t*)(m)->mmap + (m)->size; \
         md = (EFI_MEMORY_DESCRIPTOR*)((uint8_t*)(md) + (m)->desc_size))

#endif