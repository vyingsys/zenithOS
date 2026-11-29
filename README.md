# zenithOS (zOS)

[![Project Status: WIP – Initial development is in progress, but there has not yet been a stable, usable release suitable for the public.](https://www.repostatus.org/badges/latest/wip.svg)](https://www.repostatus.org/#wip)
[![License: GPL-2.0-only](https://img.shields.io/badge/license-GPL--2.0--only-blue)](LICENSE)
![Arch: x86-64](https://img.shields.io/badge/arch-x86--64-lightgrey)
![Boot: UEFI](https://img.shields.io/badge/boot-UEFI-lightgrey)
![Language: C](https://img.shields.io/badge/language-C-lightgrey)
![Assembler: NASM](https://img.shields.io/badge/asm-NASM-lightgrey)
![Last commit](https://img.shields.io/github/last-commit/vyingsys/zenithOS)
![Code size](https://img.shields.io/github/languages/code-size/vyingsys/zenithOS)

A hobby operating system for x86-64, booting through UEFI.

This is a rebuild of an earlier codebase. It is in early development and
not meant for general use.

## Current state

- UEFI bootloader with ELF kernel loading
- GDT, IDT, TSS and legacy PIC
- Physical memory: memblock, buddy allocator, SLUB allocator
- Paging, MMIO mappings and PAT
- Framebuffer console and RTC driver

Not yet implemented: ACPI, APIC, SMP, scheduler.

## Requirements

On Arch Linux:

```sh
sudo pacman -Syu --needed base-devel nasm gnu-efi libisoburn
```

## Building

```sh
make                # build bootloader and kernel
make FONT=8x8       # use the 8x8 font instead of the default 8x16 VGA font
make iso            # create boot.iso
make clean
```

To write the image to a USB drive:

```sh
make flash USB=/dev/sdX
```

**This overwrites the target device.** Check its name with `lsblk` first.

## License

GPL-2.0-only. See [LICENSE](LICENSE).

Third-party material:

- 8x16 font: `lib/fonts/font_8x16.c` from the Linux kernel (GPL-2.0)
- 8x8 font: [font8x8](https://github.com/dhepper/font8x8) by Daniel Hepper,
  based on work by Marcel Sondaar and IBM (public domain)
