/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef TUI_H
#define TUI_H

EFI_INPUT_KEY InputWaitKey(void);
void TuiMain(BootInfo* info, EFI_GRAPHICS_OUTPUT_PROTOCOL* Gop, EFI_MEMORY_DESCRIPTOR* Map, UINTN MapSize, UINTN DescriptorSize);

#endif