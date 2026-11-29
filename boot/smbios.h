/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef SMBIOS_H
#define SMBIOS_H

#include <zos/bootInfo.h>

extern EFI_GUID SmbiosTableGuid;
#ifndef SMBIOS_ENTRY_POINT
typedef struct {
    UINT8 AnchorString[4];
    UINT8 Checksum;
    UINT8 Length;
    UINT8 MajorVersion;
    UINT8 MinorVersion;
    UINT16 MaxStructureSize;
    UINT8 EntryPointRevision;
    UINT8 FormattedArea[5];
    UINT8 IntermediateAnchorString[5];
    UINT8 IntermediateChecksum;
    UINT16 TableLength;
    UINT32 TableAddress;
    UINT16 NumberOfStructures;
    UINT8 BCDRevision;
} __attribute__((packed)) SMBIOS_ENTRY_POINT;
#endif

#ifndef SMBIOS_HEADER
typedef struct {
    UINT8 Type;
    UINT8 Length;
    UINT16 Handle;
} __attribute__((packed)) SMBIOS_HEADER;
#endif

#ifndef SMBIOS_TYPE17
typedef struct {
    SMBIOS_HEADER Header;
    UINT8 PhysicalMemoryArrayHandle[2];
    UINT16 MemoryErrorInformationHandle;
    UINT16 TotalWidth;
    UINT16 DataWidth;
    UINT16 Size;
    UINT8 FormFactor;
    UINT8 DeviceSet;
    UINT8 DeviceLocator;
    UINT8 BankLocator;
    UINT8 MemoryType;
    UINT16 TypeDetail;
    UINT16 Speed;
    UINT8 Manufacturer;
    UINT8 SerialNumber;
    UINT8 AssetTag;
    UINT8 PartNumber;
    UINT8 Attributes;
    UINT32 ExtendedSize;
    UINT16 ConfiguredMemorySpeed;
} __attribute__((packed)) SMBIOS_TYPE17;
#endif

EFI_STATUS SmbiosParseMemoryInfo(EFI_SYSTEM_TABLE* SystemTable, BootInfo* bootInfo);

#endif