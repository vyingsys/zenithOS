/* SPDX-License-Identifier: GPL-2.0-only */
#include <efi.h>
#include <efilib.h>
#include "efiElfLoader.h"
#include "font.h"
#include "paging.h"

EFI_GUID FileInfoGuid = EFI_FILE_INFO_ID;

EFI_STATUS LoadFile(EFI_HANDLE ImageHandle, CHAR16* FileName, void** Buffer, UINTN* Size) {
    EFI_STATUS Status;
    EFI_LOADED_IMAGE_PROTOCOL *LoadedImage;
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *FileSystem;
    EFI_FILE_PROTOCOL *Root = NULL;
    EFI_FILE_PROTOCOL *File = NULL;

    Status = uefi_call_wrapper(BS->HandleProtocol, 3, ImageHandle, &LoadedImageProtocol, (void**)&LoadedImage);
    if(EFI_ERROR(Status)) return Status;

    Status = uefi_call_wrapper(BS->HandleProtocol, 3, LoadedImage->DeviceHandle, &FileSystemProtocol, (void**)&FileSystem);
    if(EFI_ERROR(Status)) return Status;

    Status = uefi_call_wrapper(FileSystem->OpenVolume, 2, FileSystem, &Root);
    if(EFI_ERROR(Status)) return Status;

    Status = uefi_call_wrapper(Root->Open, 5, Root, &File, FileName, EFI_FILE_MODE_READ, 0);
    uefi_call_wrapper(Root->Close, 1, Root); 
    if(EFI_ERROR(Status)) return Status;

    EFI_FILE_INFO *FileInfo;
    UINTN FileInfoSize = sizeof(EFI_FILE_INFO) + 512;
    Status = uefi_call_wrapper(BS->AllocatePool, 3, EfiLoaderData, FileInfoSize, (void**)&FileInfo);
    if(EFI_ERROR(Status)) {
        uefi_call_wrapper(File->Close, 1, File);
        return Status;
    }

    Status = uefi_call_wrapper(File->GetInfo, 4, File, &FileInfoGuid, &FileInfoSize, FileInfo);
    if(EFI_ERROR(Status)) {
        uefi_call_wrapper(BS->FreePool, 1, FileInfo);
        uefi_call_wrapper(File->Close, 1, File);
        return Status;
    }

    *Size = FileInfo->FileSize;
    uefi_call_wrapper(BS->FreePool, 1, FileInfo);

    Status = uefi_call_wrapper(BS->AllocatePool, 3, EfiLoaderData, *Size, Buffer);
    if(EFI_ERROR(Status)) {
        uefi_call_wrapper(File->Close, 1, File);
        return Status;
    }

    Status = uefi_call_wrapper(File->Read, 3, File, Size, *Buffer);
    uefi_call_wrapper(File->Close, 1, File);

    return Status;
}

EFI_STATUS LoadELF(EFI_HANDLE ImageHandle, CHAR16* FileName, void** EntryPoint, UINT64* KernelPhysBase, UINT64* KernelSize, UINT64* PML4) {
    void* FileBuffer = NULL;
    UINTN FileSize = 0;
    EFI_STATUS Status;

    Status = LoadFile(ImageHandle, FileName, &FileBuffer, &FileSize);
    if(EFI_ERROR(Status)) return Status;

    Elf64_Ehdr* ElfHeader = (Elf64_Ehdr*)FileBuffer;

    if(ElfHeader->magic != ELF_MAGIC) {
        ConPrintf("\n@f[LOAD]: Invalid ELF magic! 0x%x vs expected 0x%x", ElfHeader->magic, ELF_MAGIC);
        return EFI_INVALID_PARAMETER;
    }
    if(ElfHeader->class != 2) {
        ConPrintf("\n@f[LOAD]: ELF is not 64-bit!");
        return EFI_INVALID_PARAMETER;
    }

    Elf64_Phdr* ProgramHeaders = (Elf64_Phdr*)((UINT8*)FileBuffer + ElfHeader->phoff);

    UINT64 ReqMinAddr = 0xFFFFFFFFFFFFFFFF;
    UINT64 ReqMaxAddr = 0;

    for(UINT16 i = 0; i < ElfHeader->phnum; i++) {
        Elf64_Phdr* Phdr = &ProgramHeaders[i];
        if(Phdr->type == PT_LOAD) {
            UINT64 SegStart = Phdr->paddr;
            UINT64 SegEnd = SegStart + Phdr->memsz;
            if(SegStart < ReqMinAddr) ReqMinAddr = SegStart;
            if(SegEnd > ReqMaxAddr) ReqMaxAddr = SegEnd;
        }
    }

    if(ReqMinAddr == 0xFFFFFFFFFFFFFFFF) {
        ConPrintf("\n@f[LOAD]: ELF has not PT_LOAD segments!");
        return EFI_INVALID_PARAMETER;
    }

    UINT64 TotalSize = ReqMaxAddr - ReqMinAddr;
    UINTN TotalPages = (TotalSize + 0xFFF) / 0x1000;

    EFI_PHYSICAL_ADDRESS BlkStart = ReqMinAddr;
    Status = uefi_call_wrapper(BS->AllocatePages, 4, AllocateAddress, EfiLoaderData, TotalPages, &BlkStart);
    if(EFI_ERROR(Status)) {
        BlkStart = 0xFFFFFFFF;
        Status = uefi_call_wrapper(BS->AllocatePages, 4, AllocateAnyPages, EfiLoaderData, TotalPages, &BlkStart);
        if(EFI_ERROR(Status)) {
            ConPrintf("\n@f[LOAD]: Could not allocate memory for kernel!");
            return Status;
        }
    }

    for(UINT16 i = 0; i < ElfHeader->phnum; i++) {
        Elf64_Phdr* Phdr = &ProgramHeaders[i];
        if(Phdr->type == PT_LOAD) {
            UINT64 OffsetInBlk = Phdr->paddr - ReqMinAddr;
            UINT8* Dest = (UINT8*)(BlkStart + OffsetInBlk);
            UINT8* Src = (UINT8*)FileBuffer + Phdr->offset;
            for(UINT64 j = 0; j < Phdr->filesz; j++) {
                Dest[j] = Src[j];
            }
            for(UINT64 j = Phdr->filesz; j < Phdr->memsz; j++) {
                Dest[j] = 0;
            }
            UINT64 VirtualBase = Phdr->vaddr;
            UINT64 PhysicalBase = (UINT64)Dest;
            UINTN Pages = (Phdr->memsz + 0xFFF) / 0x1000;
            for(UINTN p = 0; p < Pages; p++) {
                if(EFI_ERROR(MapPage(PML4, VirtualBase + (p * 4096), PhysicalBase + (p * 4096), 0x3))) {
                    return EFI_UNSUPPORTED;
                }
            }
        }
    }

    *EntryPoint = (void*)ElfHeader->entry;
    *KernelPhysBase = BlkStart;
    *KernelSize = TotalPages * 0x1000;

    uefi_call_wrapper(BS->FreePool, 1, FileBuffer);

    return EFI_SUCCESS;
}
