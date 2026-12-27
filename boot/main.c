/* SPDX-License-Identifier: GPL-2.0-only */
#include <efi.h>
#include <efilib.h>
#include <zos/bootInfo.h>
#include <boot/font.h>
#include <boot/efiElfLoader.h>
#include <boot/smbios.h>
#include "tui.h"
#include "paging.h"

#define PAGE_SIZE 4096
#define PAGE_SIZE_2MB 0x200000ULL

static EFI_GUID Acpi20TableGuid = {
    0x8868e871, 0xe4f1, 0x11d3,
    { 0xbc, 0x22, 0x00, 0x80, 0xc7, 0x3c, 0x88, 0x81 }
};

EFI_STATUS efi_main(EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE *SystemTable) {
    InitializeLib(ImageHandle, SystemTable);

    EFI_GRAPHICS_OUTPUT_PROTOCOL *Gop = NULL;
    EFI_STATUS Status = uefi_call_wrapper(BS->LocateProtocol, 3, &GraphicsOutputProtocol, NULL, (void**)&Gop);

    if(EFI_ERROR(Status) || Gop == NULL) {
        return EFI_UNSUPPORTED;
    }
    if(Gop->Mode->Info->PixelFormat == PixelBltOnly || Gop->Mode->Info->PixelFormat == PixelBitMask) {
        return EFI_UNSUPPORTED;
    }

    if(EFI_ERROR(GfxInit(Gop))) {
        return EFI_UNSUPPORTED;
    }
    ConInit(1, 0xC8C8C8, 0x050505);
    
    EFI_PHYSICAL_ADDRESS bootInfo_phys = 0;
    UINTN bootInfo_pages = EFI_SIZE_TO_PAGES(sizeof(BootInfo));
    Status = uefi_call_wrapper(BS->AllocatePages, 4, AllocateAnyPages, EfiLoaderData, bootInfo_pages, &bootInfo_phys);
    if(EFI_ERROR(Status)) {
        return EFI_UNSUPPORTED;
    }
    BootInfo* bootInfo = (BootInfo*)bootInfo_phys;
    SetMem(bootInfo, sizeof(BootInfo), 0);
    
    bootInfo->FramebufferAddress = Gop->Mode->FrameBufferBase;
    bootInfo->FramebufferWidth = Gop->Mode->Info->HorizontalResolution;
    bootInfo->FramebufferHeight = Gop->Mode->Info->VerticalResolution;
    bootInfo->FramebufferPitch = Gop->Mode->Info->PixelsPerScanLine;
    bootInfo->FramebufferBpp = 32;
    bootInfo->FramebufferSize = Gop->Mode->FrameBufferSize;
    bootInfo->FramebufferPixelFormat = Gop->Mode->Info->PixelFormat;

    Status = SmbiosParseMemoryInfo(SystemTable, bootInfo);
    if(EFI_ERROR(Status)) {
        ConPrintf("\n@f[SMBIOS]: SMBIOS did not answer, memory info not available");
    }

    void* RsdpFound = NULL;

    for(UINTN i = 0; i < SystemTable->NumberOfTableEntries; i++) {
        EFI_CONFIGURATION_TABLE* entry = &SystemTable->ConfigurationTable[i];
        if(CompareMem(&entry->VendorGuid, &Acpi20TableGuid, sizeof(EFI_GUID)) == 0) {
            RsdpFound = entry->VendorTable;
            break;
        }
    }

    if(RsdpFound != NULL) {
        bootInfo->RsdpAddress = (UINT64)RsdpFound;
    } else {
        ConPrintf("\n@f[ACPI]: Could not find ACPI 2.0 RSDP!");
        while(1);
    }

    void* KernelEntry = NULL;
    UINT64 KernelBase = 0;
    UINT64 KernelSize = 0;
    UINT64* KernelPML4 = NULL;
    uefi_call_wrapper(BS->AllocatePages, 4, AllocateAnyPages, EfiLoaderData, 1, (EFI_PHYSICAL_ADDRESS*)&KernelPML4);
    SetMem(KernelPML4, 4096, 0);

    Status = LoadELF(ImageHandle, L"kernel.elf", &KernelEntry, &KernelBase, &KernelSize, KernelPML4);
    
    if(EFI_ERROR(Status)) {
        ConPrintf("\n@f[LOAD]: Could not load kernel! FATAL!");
        while(1);
    }
    bootInfo->KernelPhysBase = KernelBase;
    bootInfo->KernelSize = KernelSize;
    EFI_PHYSICAL_ADDRESS ApTrampolineAddr = 0xFFFFF;
    Status = uefi_call_wrapper(BS->AllocatePages, 4, AllocateMaxAddress, EfiLoaderData, 1, (EFI_PHYSICAL_ADDRESS*)&ApTrampolineAddr);
    if(EFI_ERROR(Status)) {
        ConPrintf("\n@f[LOAD]: Could not allocate AP trampoline!");
        while(1);
    }
    bootInfo->ApTrampolineBase = ApTrampolineAddr;

    EFI_MEMORY_DESCRIPTOR* TempMap = NULL;
    UINTN MapSize = 0, MapKey, DescriptorSize;
    UINT64 MapBufferSize = 0;
    UINT32 DescriptorVersion;

    MapSize = MapBufferSize;
    uefi_call_wrapper(BS->GetMemoryMap, 5, &MapSize, TempMap, &MapKey, &DescriptorSize, &DescriptorVersion);
    MapSize += 4 * DescriptorSize;
    MapBufferSize = MapSize;
    uefi_call_wrapper(BS->AllocatePool, 3, EfiLoaderData, MapSize, (void**)&TempMap);
    MapSize = MapBufferSize;
    Status = uefi_call_wrapper(BS->GetMemoryMap, 5, &MapSize, TempMap, &MapKey, &DescriptorSize, &DescriptorVersion);
    UINT64 HighestAddr = 0;

    if(!EFI_ERROR(Status)) {
        UINT64 NumEntries = MapSize / DescriptorSize;
        for(UINT64 i = 0; i < NumEntries; i++) {
            EFI_MEMORY_DESCRIPTOR* desc = (EFI_MEMORY_DESCRIPTOR*)((UINT8*)TempMap + (i * DescriptorSize));
            UINT64 base = desc->PhysicalStart;
            UINT64 end = base + (desc->NumberOfPages * PAGE_SIZE);
            if(desc->NumberOfPages == 0) {
                continue;
            }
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
                    if(end > HighestAddr) HighestAddr = end;
                    break;
                default:
                    break;
            }
            if(desc->Type == EfiConventionalMemory || desc->Type == EfiLoaderCode || desc->Type == EfiLoaderData ||
                desc->Type == EfiBootServicesCode || desc->Type == EfiBootServicesData) {
                    UINT64 base_2m = (base + PAGE_SIZE_2MB - 1) & ~(PAGE_SIZE_2MB - 1);
                    UINT64 end_2m = end & ~(PAGE_SIZE_2MB - 1);
                    if(base_2m >= end_2m) {
                        for(UINT64 i = base; i < end; i += PAGE_SIZE) {
                            if(EFI_ERROR(MapPage(KernelPML4, i, i, 0x3))) {
                                ConPrintf("\n@f[MAP]: Could not map memory!");
                                while(1);
                            }
                        }
                        continue;
                    }
                    if(EFI_ERROR(MapRange(KernelPML4, base_2m, end_2m, 0x83))) {
                        ConPrintf("\n@f[MAP]: Could not map memory!");
                        while(1);
                    }
                    if(base < base_2m) {
                        for(UINT64 i = base; i < base_2m; i += PAGE_SIZE) {
                            if(EFI_ERROR(MapPage(KernelPML4, i, i, 0x3))) {
                                ConPrintf("\n@f[MAP]: Could not map memory!");
                                while(1);
                            }
                        }
                    }
                    if(end > end_2m) {
                        for(UINT64 i = end_2m; i < end; i += PAGE_SIZE) {
                            if(EFI_ERROR(MapPage(KernelPML4, i, i, 0x3))) {
                                ConPrintf("\n@f[MAP]: Could not map memory!");
                                while(1);
                            }
                        }
                    }
                }
        }
        if(EFI_ERROR(MapRange(KernelPML4, bootInfo->FramebufferAddress, bootInfo->FramebufferAddress + bootInfo->FramebufferSize, 0x83 | 0x18))) {
            ConPrintf("\n@f[MAP]: Could not map framebuffer!");
            while(1);
        }
    } else {
        ConPrintf("\n@f[MAP]: Could not map memory! TempMap is invalid!");
        while(1);
    }

    bootInfo->MaxRamAddr = HighestAddr;
    TuiMain(bootInfo, Gop, TempMap, MapSize, DescriptorSize);
    uefi_call_wrapper(BS->FreePool, 1, TempMap);
    
    ConPrintf("\n@i[BOOT]: Booting!");
    ConClearScreen();
    GfxFreeBackBuffer();

    MapSize = 0;
    EFI_MEMORY_DESCRIPTOR* MemMap = NULL;
    MapSize = 0;
    Status = uefi_call_wrapper(BS->GetMemoryMap, 5, &MapSize, MemMap, &MapKey, &DescriptorSize, &DescriptorVersion);
    MapSize += 4 * DescriptorSize;
    MapBufferSize = MapSize;
    Status = uefi_call_wrapper(BS->AllocatePool, 3, EfiLoaderData, MapSize, (void**)&MemMap);
    MapSize = MapBufferSize;
    Status = uefi_call_wrapper(BS->GetMemoryMap, 5, &MapSize, MemMap, &MapKey, &DescriptorSize, &DescriptorVersion);

    bootInfo->MemoryMap = MemMap;
    bootInfo->CurrPML4Addr = (UINT64)KernelPML4;

    uefi_call_wrapper(BS->SetWatchdogTimer, 4, 0, 0, 0, NULL);
    Status = uefi_call_wrapper(BS->ExitBootServices, 2, ImageHandle, MapKey);

    if(EFI_ERROR(Status)) {
        MapSize = MapBufferSize;
        Status = uefi_call_wrapper(BS->GetMemoryMap, 5, &MapSize, MemMap, &MapKey, &DescriptorSize, &DescriptorVersion);
        Status = uefi_call_wrapper(BS->ExitBootServices, 2, ImageHandle, MapKey);
    }
    if(EFI_ERROR(Status)) {
        ConPrintf("\n@f[MAP]: Failure on getting final MemoryMap! FATAL!");
        while(1);
    }
    bootInfo->MemoryMapSize = MapSize;
    bootInfo->MemoryMapDescriptorSize = DescriptorSize;

    // JUMP!
    __asm__ volatile("mov %0, %%cr3" : : "r"((uint64_t)KernelPML4) : "memory");
    KernelEntryPoint kernel_start = (KernelEntryPoint)KernelEntry;
    kernel_start(bootInfo);

    return EFI_SUCCESS;
}
