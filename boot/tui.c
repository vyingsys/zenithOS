/* SPDX-License-Identifier: GPL-2.0-only */
#include <efi.h>
#include <efilib.h>
#include <zos/bootInfo.h>
#include <zos/string.h>
#include "tui.h"
#include "font.h"
#include "paging.h"

EFI_INPUT_KEY InputWaitKey(void) {
    EFI_INPUT_KEY Key;
    Key.ScanCode = 0;
    Key.UnicodeChar = 0;
    EFI_STATUS Status;
    UINTN Index;
    do{
        uefi_call_wrapper(BS->WaitForEvent, 3, 1, &ST->ConIn->WaitForKey, &Index);
        Status = uefi_call_wrapper(ST->ConIn->ReadKeyStroke, 2, ST->ConIn, &Key);
    } while(Status == EFI_NOT_READY);
    return Key;
}

typedef enum {
    TUI_NONE,
    TUI_CONTENT,
    TUI_FULL
} TuiRedrawMode;

typedef struct {
    const char* Title;
    void (*Draw)(void);
    TuiRedrawMode(*OnKey)(EFI_INPUT_KEY);
} TuiTab;

#define TUI_TABS 4
static TuiTab Tab[TUI_TABS];
static UINTN Current = 0;

typedef struct {
    BootInfo* Info;
    EFI_GRAPHICS_OUTPUT_PROTOCOL* Gop;
    EFI_MEMORY_DESCRIPTOR* Map;
    UINTN MapSize;
    UINTN DescriptorSize;
} TuiCtx;

static TuiCtx Ctx;

static void DrawGop(void) {
    ConPrintf("@iResolution: @t%ux%u", Ctx.Gop->Mode->Info->HorizontalResolution, Ctx.Gop->Mode->Info->VerticalResolution);
    ConPrintf("\n@iPixel per Scanline: @t%u", Ctx.Gop->Mode->Info->PixelsPerScanLine);
    const char* PixForm;
    switch(Ctx.Gop->Mode->Info->PixelFormat) {
        case PixelRedGreenBlueReserved8BitPerColor: {
            PixForm = "RGBR 8 Bits per Color";
            break;
        }
        case PixelBlueGreenRedReserved8BitPerColor: {
            PixForm = "BGRR 8 Bits per Color";
            break;
        }
        case PixelBitMask: {
            PixForm = "BitMask";
            break;
        }
        case PixelBltOnly: {
            PixForm = "Blit Only";
            break;
        }
        default: {
            PixForm = "Unknown";
            break;
        }
    }
    ConPrintf("\n@iPixel Format: @t%s", PixForm);
    ConPrintf("\n@iFramebuffer Base Address: @t%x", Ctx.Gop->Mode->FrameBufferBase);
    ConPrintf("\n@iFramebuffer Size: @t%x", Ctx.Gop->Mode->FrameBufferSize);
    ConPrintf("\n@iCurrent Framebuffer Mode: @t%u", Ctx.Gop->Mode->Mode);
    ConPrintf("\n@iTotal Framebuffer Mode Entries: @t%u", Ctx.Gop->Mode->MaxMode);
}

static void DrawInfo(void) {
    ConPrintf("@iInstalled RAM: @t%u MiB", (Ctx.Info->InstalledRamBytes >> 20));
    ConPrintf("\n@iHighest RAM Address: @t%x", Ctx.Info->MaxRamAddr);
    ConPrintf("\n@iKernel Physical Base: @t%x", Ctx.Info->KernelPhysBase);
    ConPrintf("\n@iKernel Size: @t%x", Ctx.Info->KernelSize);
    ConPrintf("\n@iAP Trampoline Address: @t%x", Ctx.Info->ApTrampolineBase);
    ConPrintf("\n@iUser Code Physical Base: @t%x", (UINT64)(UINTN)Ctx.Info->UserPhysBase);
    ConPrintf("\n@iUser Code Size: @t%x", Ctx.Info->UserSize);
    ConPrintf("\n@iCurrent PML4: @t%x", Ctx.Info->CurrPML4Addr);
    ConPrintf("\n@iRSDP Address: @t%x", Ctx.Info->RsdpAddress);
    if((Ctx.Info->MemoryModules == NULL) || (Ctx.Info->MemoryModuleCount == 0)) {
        ConPrintf("\n@iMemory Module Count: @fNONE");
    } else {
        ConPrintf("\n@iMemory Module Count: @t%u", Ctx.Info->MemoryModuleCount);
        for(UINT32 i = 0; i < Ctx.Info->MemoryModuleCount; i++) {
            ConPrintf("\n@iMemory Module #%u:", i);
            ConPrintf("\n@i Size: @t%u MiB", (Ctx.Info->MemoryModules[i].SizeBytes >> 20));
            ConPrintf("\n@i Speed: ");
            if(Ctx.Info->MemoryModules[i].Speed > 0) {
                ConPrintf("%u MT/s", Ctx.Info->MemoryModules[i].Speed);
            } else ConPrintf("@f- - - MT/s");
            ConPrintf("\n@i Memory Type: @t%x ", Ctx.Info->MemoryModules[i].MemoryType);
            if(Ctx.Info->MemoryModules[i].MemoryType == 0x3) {
                ConPrintf("@s(DRAM)");
            } else if(Ctx.Info->MemoryModules[i].MemoryType == 0x07) {
                ConPrintf("@s(RAM)");
            } else if(Ctx.Info->MemoryModules[i].MemoryType == 0x1A) {
                ConPrintf("@s(DDR4)");
            } else if(Ctx.Info->MemoryModules[i].MemoryType == 0x22) {
                ConPrintf("@s(DDR5)");
            } else ConPrintf("@f(Unknown)");
            ConPrintf("\n@i Form Factor: @t%x", Ctx.Info->MemoryModules[i].FormFactor);
            if(Ctx.Info->MemoryModules[i].FormFactor == 0x9) {
                ConPrintf("@s(DIMM)");
            } else ConPrintf("@f(Unknown)");
        }
    }
}


static void DrawPadding(UINT32 Count) {
    for(UINT32 i = 0; i < Count; i++) {
        ConPrintf(" ");
    }
}

static const char* MemTypeNames[] = {
    [0] = "Reserved    ",
    [1] = "Loader Code ",
    [2] = "Loader Data ",
    [3] = "Boot Code   ",
    [4] = "Boot Data   ",
    [5] = "Runtime Code",
    [6] = "Runtime Data",
    [7] = "Conventional",
    [8] = "Unusable    ",
    [9] = "ACPI Reclaim",
    [10] = "ACPI Mem NVS",
    [11] = "MMIO        ",
    [12] = "MMIO Port   ",
    [13] = "PAL Code    ",
    [14] = "Persistent  ",
    [15] = "Unaccepted  "
};

static const char* MemTypeName(UINT32 Type) {
    if(Type >= sizeof(MemTypeNames) / sizeof(MemTypeNames[0])) {
        return "Unknown     ";
    }
    return MemTypeNames[Type];
}

typedef struct {
    UINT64 Mask;
    const char* Name;
} MemFlag;

static const MemFlag MemFlags[] = {
    {EFI_MEMORY_RUNTIME, "RUN"},
    {EFI_MEMORY_XP, "XP"},
    {EFI_MEMORY_RO, "RO"},
    {EFI_MEMORY_SP, "SP"},
    {EFI_MEMORY_NV, "NV"},
    {EFI_MEMORY_WB, "WB"},
    {EFI_MEMORY_WT, "WT"},
    {EFI_MEMORY_WC, "WC"},
    {EFI_MEMORY_UC, "UC"}
};

static void PrintFlag(UINT64 Attr, const MemFlag* F) {
    ConPrintf("|");
    if(Attr & F->Mask) {
        ConPrintf("%s", F->Name);
    } else {
        UINT32 Len = 0;
        for(const char* p = F->Name; *p; p++) Len++;
        DrawPadding(Len);
    }
}

static UINT32 Count = 0;
static UINT32 Visible = 0;
static UINT32 Offset = 0;
static void DrawMap(void) {
    Count = Ctx.MapSize / Ctx.DescriptorSize;
    Visible = ConGetScreenRows() - 5;
    UINT32 End = Offset + Visible;
    if(End > Count) End = Count;
    UINT64 TscA = __builtin_ia32_rdtsc();
    for(UINT32 i = Offset; i < End; i++) {
        EFI_MEMORY_DESCRIPTOR* Desc = (EFI_MEMORY_DESCRIPTOR*)((UINT8*)Ctx.Map + i * Ctx.DescriptorSize);
        if(i != Offset) ConPrintf("\n");
        ConPrintf("%4u: [%s", i, MemTypeName(Desc->Type));
        for(UINT32 j = 0; j < (sizeof(MemFlags) / sizeof(MemFlag)); j++) {
            PrintFlag(Desc->Attribute, &MemFlags[j]);
        }
        ConPrintf("] [%16x-%16x]", Desc->PhysicalStart, Desc->PhysicalStart + Desc->NumberOfPages * 4096 - 1);
        ConPrintf(" (%u MB)", Desc->NumberOfPages >> 8);
    }
    UINT64 TscB = __builtin_ia32_rdtsc();
    ConPrintf("\n  Time took to update descriptors: %x", TscB - TscA);
}

static TuiRedrawMode OnKeyMap(EFI_INPUT_KEY Key) {
    UINT32 Max = (Count > Visible) ? Count - Visible : 0;
    if(Offset > Max) Offset = Max;
    UINT32 Old = Offset;
    UINT32 Step = 0;
    BOOLEAN Up = FALSE;

    switch(Key.ScanCode) {
        case SCAN_UP:{
            Step = 1;
            Up = TRUE;
            break;
        }
        case SCAN_DOWN:{
            Step = 1;
            Up = FALSE;
            break;
        }
        case SCAN_PAGE_UP:{
            Step = Visible;
            Up = TRUE;
            break;
        }
        case SCAN_PAGE_DOWN:{
            Step = Visible;
            Up = FALSE;
            break;
        }
        default: return TUI_NONE;
    }

    if(Up) {
        Offset = (Offset > Step) ? Offset - Step : 0;
    } else {
        Offset = (Max - Offset > Step) ? Offset + Step : Max;
    }

    return (Offset != Old) ? TUI_CONTENT : TUI_NONE;
}


static void DrawACPI(void) {
    ConPrintf("@iRSDP Table found at: @t%x", Ctx.Info->RsdpAddress);
}


static void TuiRedraw(TuiRedrawMode Mode) {
    if(Mode == TUI_NONE) return;
    if(Mode == TUI_CONTENT) {
        ConClearViewport();
        Tab[Current].Draw();
        GfxFlush();
        return;
    }
    ConResetViewport();
    ConClearScreen();
    ConSetCursor(0, 0);
    ConSetScale(2);
    for(UINT8 i = 0; i < TUI_TABS; i++) {
        if(i == Current) {
            ConSetColor(0x050505);
            ConSetBackgroundColor(0xC8C8C8);
            ConPrintf(" %s ", Tab[i].Title);
            ConSetBackgroundColor(0x050505);
            ConSetColor(0xC8C8C8);
        } else {
            ConPrintf(" %s ", Tab[i].Title);
        }
    }
    ConSetScale(1);
    ConDrawBox(0, 2, ConGetScreenColumns(), ConGetScreenRows() - 2, 0xC8C8C8);
    ConSetViewport(1, 3, ConGetScreenColumns() - 1, ConGetScreenRows() - 1);
    Tab[Current].Draw();
    GfxFlush();
}

void TuiMain(BootInfo* info, EFI_GRAPHICS_OUTPUT_PROTOCOL* Gop, EFI_MEMORY_DESCRIPTOR* Map, UINTN MapSize, UINTN DescriptorSize) {
    Ctx.Info = info;
    Ctx.Gop = Gop;
    Ctx.Map = Map;
    Ctx.MapSize = MapSize;
    Ctx.DescriptorSize = DescriptorSize;
    Tab[0].Title = "GOP";
    Tab[0].Draw = DrawGop;
    Tab[0].OnKey = NULL;
    Tab[1].Title = "INFO";
    Tab[1].Draw = DrawInfo;
    Tab[1].OnKey = NULL;
    Tab[2].Title = "MAP";
    Tab[2].Draw = DrawMap;
    Tab[2].OnKey = OnKeyMap;
    Tab[3].Title = "ACPI";
    Tab[3].Draw = DrawACPI;
    Tab[3].OnKey = NULL;
    TuiRedraw(TUI_FULL);
    while(1) {
        EFI_INPUT_KEY Key = InputWaitKey();
        if(Key.UnicodeChar == '\r') break;
        TuiRedrawMode Redraw = TUI_NONE;
        if(Key.ScanCode == SCAN_RIGHT) {
            Current = (Current + 1) % TUI_TABS;
            Redraw = TUI_FULL;
        } else if(Key.ScanCode == SCAN_LEFT) {
            Current = (Current + TUI_TABS - 1) % TUI_TABS;
            Redraw = TUI_FULL;
        } else if(Tab[Current].OnKey) {
            Redraw = Tab[Current].OnKey(Key);
        }
        if(Redraw != TUI_NONE) TuiRedraw(Redraw);
    }
    return;
}
