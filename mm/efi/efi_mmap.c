/* SPDX-License-Identifier: GPL-2.0-only */
#include <zos/mm/efi_mmap.h>

void efi_mmap_init(efi_mmap_t* m, void* raw, uint64_t size, uint64_t desc_size) {
    m->mmap = raw;
    m->size = size;
    m->desc_size = desc_size;
}
