/* SPDX-License-Identifier: GPL-2.0-only */
#include <efi.h>
#include <efilib.h>
#include <boot/font.h>
#include <boot/smbios.h>

EFI_GUID SmbiosTableGuid = SMBIOS_TABLE_GUID;

static SMBIOS_ENTRY_POINT* SmbiosFindEntry(EFI_SYSTEM_TABLE* SystemTable) {
    for(UINTN i = 0; i < SystemTable->NumberOfTableEntries; i++) {
        EFI_CONFIGURATION_TABLE* entry = &SystemTable->ConfigurationTable[i];
        if(!CompareMem(&entry->VendorGuid, &SmbiosTableGuid, sizeof(EFI_GUID))) {
            SMBIOS_ENTRY_POINT* ep = (SMBIOS_ENTRY_POINT*)entry->VendorTable;
            if(!CompareMem(&ep->AnchorString, "_SM_", 4)) {
                return ep;
            }
            return NULL;
        }
    }
    return NULL;
}

static UINT64 SmbiosModuleSizeMB(const SMBIOS_TYPE17* m) {
    if(m->Size == 0) {
        return 0;
    } else if(m->Size == 0xFFFF) {
        return 0;
    } else if(m->Size == 0x7FFF) {
        if(m->Header.Length >= 0x20) {
            return m->ExtendedSize & 0x7FFFFFFF;
        } else return 0;
    } else {
        if(m->Size & 0x8000) {
            return (m->Size & 0x7FFF) / 1024;
        } else return m->Size;
    }
}

static UINT8* SmbiosNext(UINT8* current, UINT8* end) {
    if(current + sizeof(SMBIOS_HEADER) > end) return NULL;
    SMBIOS_HEADER* hdr = (SMBIOS_HEADER*)current;
    if(hdr->Type == 127) {
        return NULL;
    }
    if(hdr->Length < sizeof(SMBIOS_HEADER)) {
        return NULL;
    }
    UINT8* p = current + hdr->Length;
    if(p > end) return NULL;
    while((p + 1 < end) && !((p[0] == 0) && p[1] == 0)) {
        p++;
    }
    if(p + 1 >= end) {
        return NULL;
    }
    return p + 2;
}

EFI_STATUS SmbiosParseMemoryInfo(EFI_SYSTEM_TABLE* SystemTable, BootInfo* bootInfo) {
    SMBIOS_ENTRY_POINT* ep = SmbiosFindEntry(SystemTable);
    if(ep == NULL) {
        return EFI_NOT_FOUND;
    }
    UINT8* start = (UINT8*)(UINTN)ep->TableAddress;
    UINT8* end = start + ep->TableLength;
    MemoryModuleInfo mods[32];
    UINTN count = 0;
    UINT64 totalMB = 0;
    for(UINT8* curr = start; curr != NULL && curr < end; curr = SmbiosNext(curr, end)) {
        SMBIOS_TYPE17* m = (SMBIOS_TYPE17*)curr;
        if((m->Header.Type == 17) && (m->Header.Length >= 0x22)) {
            UINT64 mb = SmbiosModuleSizeMB(m);
            if(mb > 0 && count < 32) {
                mods[count].SizeBytes = mb * 1024 * 1024;
                mods[count].Speed = m->ConfiguredMemorySpeed;
                mods[count].MemoryType = m->MemoryType;
                mods[count].FormFactor = m->FormFactor;
                totalMB += mb;
                count++;
            }
        }
    }
    if(totalMB == 0 || count == 0) {
        return EFI_NOT_FOUND;
    }
    EFI_STATUS Status;
    MemoryModuleInfo* ModulesArray = NULL;
    Status = uefi_call_wrapper(BS->AllocatePool, 3, EfiLoaderData, count * sizeof(MemoryModuleInfo), (void**)&ModulesArray);
    if(ModulesArray == NULL || EFI_ERROR(Status)) {
        return EFI_OUT_OF_RESOURCES;
    }
    CopyMem(ModulesArray, mods, count * sizeof(MemoryModuleInfo));
    bootInfo->InstalledRamBytes = totalMB * 1024 * 1024;
    bootInfo->MemoryModules = ModulesArray;
    bootInfo->MemoryModuleCount = count;
    ConPrintf("\n@s[SMBIOS]: Detected RAM: %u MB", totalMB);
    ConPrintf("\n@s[SMBIOS]: Detected Modules: %u", count);
    return EFI_SUCCESS;
}
