/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef EFI_ELF_LOADER_H
#define EFI_ELF_LOADER_H

#include <zos/bootInfo.h>

extern EFI_GUID FileInfoGuid;

typedef void (__attribute__((sysv_abi)) *KernelEntryPoint)(BootInfo* bootInfo);

#define ELF_MAGIC 0x464C457F  // 0x7F 'E' 'L' 'F'

typedef struct {
    UINT32 magic;           // 0x7F 'E' 'L' 'F'
    UINT8  class;           // 1 = 32-bit, 2 = 64-bit
    UINT8  data;            // 1 = little-endian, 2 = big-endian
    UINT8  version;         // ELF version (1)
    UINT8  osabi;           // OS ABI
    UINT8  abiversion;      // ABI version
    UINT8  pad[7];          // Padding
    UINT16 type;            // Object file type
    UINT16 machine;         // Architecture
    UINT32 version2;        // Object file version
    UINT64 entry;           // Entry point address
    UINT64 phoff;           // Program header table offset
    UINT64 shoff;           // Section header table offset
    UINT32 flags;           // Processor-specific flags
    UINT16 ehsize;          // ELF header size
    UINT16 phentsize;       // Program header entry size
    UINT16 phnum;           // Number of program header entries
    UINT16 shentsize;       // Section header entry size
    UINT16 shnum;           // Number of section header entries
    UINT16 shstrndx;        // Section header string table index
} __attribute__((packed)) Elf64_Ehdr;

typedef struct {
    UINT32 type;            // Segment type
    UINT32 flags;           // Segment flags
    UINT64 offset;          // Segment file offset
    UINT64 vaddr;           // Segment virtual address
    UINT64 paddr;           // Segment physical address
    UINT64 filesz;          // Segment size in file
    UINT64 memsz;           // Segment size in memory
    UINT64 align;           // Segment alignment
} __attribute__((packed)) Elf64_Phdr;

// Program header types
#define PT_NULL    0
#define PT_LOAD    1
#define PT_DYNAMIC 2
#define PT_INTERP  3
#define PT_NOTE    4

EFI_STATUS LoadFile(EFI_HANDLE ImageHandle, CHAR16* FileName, void** Buffer, UINTN* Size);
EFI_STATUS LoadELF(EFI_HANDLE ImageHandle, CHAR16* FileName, void** EntryPoint, UINT64* KernelPhysBase, UINT64* KernelSize, UINT64* PML4);

#endif