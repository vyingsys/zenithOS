/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef FONT_EFI_H
#define FONT_EFI_H

extern UINT8 font8x8[128][8];

EFI_STATUS GfxInit(EFI_GRAPHICS_OUTPUT_PROTOCOL* Gop);
void GfxFreeBackBuffer(void);
void GfxFlush(void);
void ConInit(UINT8 scale, UINT32 fg, UINT32 bg);
void ConPrintf(const char* fmt, ...);
void ConClearScreen(void);
void ConSetColor(UINT32 color);
void ConSetBackgroundColor(UINT32 color);
void ConSetScale(UINT8 Scale);
void ConSetCursor(UINT32 x, UINT32 y);
void ConSetViewport(UINT32 x0, UINT32 y0, UINT32 x1, UINT32 y1);
void ConResetViewport(void);
void ConClearViewport(void);
void ConDrawBox(UINT32 x, UINT32 y, UINT32 w, UINT32 h, UINT32 color);
UINT32 ConGetScreenColumns(void);
UINT32 ConGetScreenRows(void);

#endif