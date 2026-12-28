/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef EFI_TYPES_H
#define EFI_TYPES_H

#include <stdint.h>

#ifndef _EFI_INCLUDE_
#ifndef UINT64_DEFINED
typedef uint64_t UINTN;
typedef uint64_t UINT64;
typedef uint32_t UINT32;
typedef uint16_t UINT16;
typedef uint8_t  UINT8;
#define UINT64_DEFINED
#endif

#ifndef EFI_MEMORY_DESCRIPTOR_DEFINED
    typedef struct {
        UINT32 Type;
        UINT32 Padding;
        UINT64 PhysicalStart;
        UINT64 VirtualStart;
        UINT64 NumberOfPages;
        UINT64 Attribute;
    } __attribute__((packed)) EFI_MEMORY_DESCRIPTOR;
    #define EFI_MEMORY_DESCRIPTOR_DEFINED
#endif

typedef enum {
    EfiReservedMemoryType,
    EfiLoaderCode,
    EfiLoaderData,  
    EfiBootServicesCode,
    EfiBootServicesData,
    EfiRuntimeServicesCode,
    EfiRuntimeServicesData,
    EfiConventionalMemory,
    EfiUnusableMemory,
    EfiACPIReclaimMemory,
    EfiACPIMemoryNVS,
    EfiMemoryMappedIO,
    EfiMemoryMappedIOPortSpace,
    EfiPalCode,
    EfiPersistentMemory,
    EfiMaxMemoryType
} EFI_MEMORY_TYPE;

static inline int efi_is_usable_memory(uint32_t type) {
    return (type == EfiConventionalMemory ||
    type == EfiBootServicesCode ||
    type == EfiBootServicesData);
}
#endif

#ifndef UEFI_DESC_OFFSET_TYPE
#define UEFI_DESC_OFFSET_TYPE           0
#endif

#ifndef UEFI_DESC_OFFSET_PHYSICAL_START
#define UEFI_DESC_OFFSET_PHYSICAL_START 8
#endif

#ifndef UEFI_DESC_OFFSET_PAGES
#define UEFI_DESC_OFFSET_PAGES          24
#endif

#endif