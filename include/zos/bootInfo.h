/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef BOOTINFO_H
#define BOOTINFO_H

#include <stdint.h>
#include <efi/efiTypes.h>

typedef struct MemoryModuleInfo {
    UINT64 SizeBytes;
    UINT16 Speed;
    UINT8  MemoryType;
    UINT8  FormFactor;
} MemoryModuleInfo;

typedef struct BootInfo {
    UINT64 FramebufferAddress;
    UINT32 FramebufferWidth;
    UINT32 FramebufferHeight;
    UINT32 FramebufferPitch; // IN PIXELS
    UINT32 FramebufferBpp;
    UINT64 FramebufferSize;
    UINT32 FramebufferPixelFormat;

    EFI_MEMORY_DESCRIPTOR* MemoryMap;
    UINTN MemoryMapSize;
    UINTN MemoryMapDescriptorSize;
    UINT64 MaxRamAddr;
    UINT64 CurrPML4Addr;

    UINT64 InstalledRamBytes;
    UINT64 ApTrampolineBase;
    UINT64 KernelPhysBase;
    UINT64 KernelSize;

    UINTN*  UserPhysBase;
    UINT64 UserSize;

    MemoryModuleInfo* MemoryModules;
    UINT32 MemoryModuleCount;

    UINT64 RsdpAddress;
} BootInfo;

/* KERNEL ONLY - DO NOT USE IN boot/ */
const BootInfo* boot_info(void);
BootInfo* boot_info_slot(void);

#endif