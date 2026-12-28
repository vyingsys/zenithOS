/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef X64_SEGMENT_DEFINITION_H
#define X64_SEGMENT_DEFINITION_H

#define KERNEL_CS 0x8ULL
#define KERNEL_DS 0x10ULL
#define SYSRET_BASE 0x18ULL
#define USER_DS 0x20ULL
#define USER_CS 0x28ULL
#define TSS_SEL 0x30ULL

_Static_assert(((SYSRET_BASE | 3ULL) + 8)  == (USER_DS | 3ULL), "sysretq SS");
_Static_assert(((SYSRET_BASE | 3ULL) + 16) == (USER_CS | 3ULL), "sysretq CS");
_Static_assert(KERNEL_DS == KERNEL_CS + 8, "syscall SS");

#endif