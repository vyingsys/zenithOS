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


| Area            | Implemented                                                               |
| --------------- | ------------------------------------------------------------------------- |
| Boot            | UEFI bootloader with ELF kernel loading                                   |
| Physical memory | memblock, zoned buddy allocator, SLUB allocator with per-CPU slabs        |
| Virtual memory  | kernel paging, MMIO mappings with selectable cache types (PAT)            |
| TLB             | per-operation batching of invalidations and table frees; local flush only |
| CPU             | GDT, TSS with dedicated stacks for double fault and NMI, IDT              |
| SMP             | application processor startup, per-CPU data                               |
| Exceptions      | register dump, page fault decoding, kernel panic that stops all CPUs      |
| ACPI            | RSDP and XSDT, MADT and HPET tables                                       |
| Interrupts      | legacy PIC masked, local APIC (xAPIC and x2APIC), I/O APIC                |
| IPIs            | remote function calls: synchronous, asynchronous and multicast            |
| Timers          | HPET delays, calibrated periodic local APIC timer, TSC timeouts, RTC      |
| Console         | framebuffer text output with two selectable fonts                         |

Not yet implemented: remote TLB shootdown, scheduler, user space, PCIe,
storage and filesystems.

## Requirements

### Build host

On Arch Linux:

```sh
sudo pacman -Syu --needed base-devel nasm gnu-efi libisoburn
```

`dosfstools` is also needed to format a USB partition.

### Target machine

- x86-64 processor with a local APIC and support for the following flags:
  - `RDTSCP`
  - `RDPID`
  - `NX`
  - `CX8`
  - `PAT`
  - `CLFLUSH`
  - `CPUID`
- UEFI firmware, with Secure Boot disabled
- ACPI 2.0 or later
- HPET, used to calibrate the local APIC timer

Generally, any desktop computer whose components were made after 2022.

## Building

```sh
make            # build the bootloader and the kernel
make iso        # create an ISO image
make help       # prints available build options
make clean
```

### Options

Options can be set in `build.conf` or on the command line. The command line
takes precedence over `build.conf`, which takes precedence over the defaults.


| Option           | Values          | Default | Meaning                                             |
| ---------------- | --------------- | ------- | --------------------------------------------------- |
| `FONT`           | `vga`, `8x8`    | `vga`   | font used by the framebuffer console                |
| `HFMT`           | `A`, `a`        | `A`     | hex format used by numfmt                           |
| `MAX_CPUS`       | 2 to 24         | 16      | maximum number of software supported CPUs           |
| `FPA_SELFTEST`   | `true`, `false` | `false` | enables`fpa_selftest`                               |
| `IPI_TEST`       | `true`, `false` | `false` | enables`ipi_selftest`; requires `MAX_CPUS` >= 2     |
| `IPI_TEST_PANIC` | 0 to 13         | 0       | panic scenario to force (0: no panic)               |
| `MEMBLOCK_DEBUG` | `true`, `false` | `false` | enables`VERBOSE_MEMBLOCK_OUTPUT`                    |
| `LOCK_STATS`     | `true`, `false` | `false` | adds statistics to locks                            |
| `BUDDY_STRESS`   | `true`, `false` | `false` | enables`buddy_smp_test`; requires `LOCK_STATS=true` |
| `SLUB_STRESS`    | `true`, `false` | `false` | enables`slub_smp_test`; requires `LOCK_STATS=true`  |

```sh
make FONT=8x8 HFMT=a
```

## Booting from USB

The USB drive needs a FAT32 partition. To create the filesystem (this
**erases the partition**):

```sh
lsblk -f                          # identify the device first
sudo mkfs.fat -F32 /dev/sdX1
```

Then build and copy the files onto it:

```sh
make flash USB=/dev/sdX1
```

`make flash` refuses targets that are not FAT, mounts the partition with
`sudo`, and overwrites files that have the same names.

Writing the ISO image to the drive with `dd` does not produce a UEFI-bootable
USB drive.

## Testing

The kernel is developed and tested on real hardware, currently on two different AMD
machines with 12 logical processors each, and in QEMU. Other systems may not work.

`mm/slub/slub_test.c` contains stress tests and negative tests for the SLUB
allocator. With `SLUB_STRESS=true LOCK_STATS=true`, `slub_smp_test()` makes all
online processors allocate and free concurrently, including frees of objects
allocated by another processor, and audits the caches after each pass.

With `IPI_TEST=true`, `smp_init()` runs `ipi_selftest()`, which needs at least two
processors. It runs deterministic API checks and stress rounds in one-to-one
and all-to-all patterns, with injected send failures, windows with interrupts
disabled and per-CPU jitter. The whole sequence is repeated up to 200 times,
stopping at the first failure. Only the APIC mode the machine is currently in
is covered.

With `FPA_SELFTEST=true`, `fpa_takeover()` runs a selftest of the page
table code: 4 KiB and 2 MiB mappings, large page splitting, rollback of a
failed map, and a check that no frames leak. It does not cover
`pt_protect`, 1 GiB leaves or the `CR4.PGE` flush path, and it runs on
one processor only.

To compile a test build, it is suggested to build using this command:

```sh
make FPA_SELFTEST=true IPI_TEST=true
```

## Source layout


| Path           | Contents                                                               |
| -------------- | ---------------------------------------------------------------------- |
| `boot/`        | UEFI bootloader                                                        |
| `kernel/`      | kernel entry point and panic                                           |
| `include/zos/` | public kernel headers                                                  |
| `mm/`          | memblock, buddy, SLUB and page metadata                                |
| `x64/`         | x86-64 code: APIC, interrupts, paging, SMP, system registers and calls |
| `drivers/`     | ACPI, hardware clocks and video                                        |
| `lib/`         | strings, number formatting, red-black tree, random numbers, TSC        |

## Roadmap

In progress: making the memory management code safe for multiple
processors (TLB shootdown through IPIs, locks never held while waiting on
another processor).

Next:

- W^X for the kernel image and the direct map;
- guard pages for kernel stacks;
- kernel threads and a scheduler.

Later, in no fixed order:

- reclaiming boot services and ACPI reclaimable memory;
- PCIe, followed by USB (xHCI), NVMe and a filesystem;
- user space and synchronisation primitives;
- ACPI expansion.

## License

GPL-2.0-only. See [LICENSE](LICENSE).

Third-party material:

- 8x16 font: `lib/fonts/font_8x16.c` from the Linux kernel (GPL-2.0)
- 8x8 font: [font8x8](https://github.com/dhepper/font8x8) by Daniel Hepper,
  based on work by Marcel Sondaar and IBM (public domain)
