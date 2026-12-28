/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef SYS_BUG_H
#define SYS_BUG_H

#include <stdint.h>
#include <stdbool.h>

#define BUGFLAG_WARNING (1 << 0)

struct bug_entry {
    int32_t  addr_disp;
    int32_t  file_disp;
    uint16_t line;
    uint16_t flags;
};

#define unlikely(x) __builtin_expect(!!(x), 0)

#define __BUG_FLAGS(fl)                                      \
    asm volatile(                                            \
        "1: ud2\n"                                           \
        ".pushsection __bug_table, \"a\"\n"                 \
        "2: .long 1b - .\n"                                  \
        "   .long %c0 - .\n"                                 \
        "   .word %c1\n"                                     \
        "   .word %c2\n"                                     \
        "   .org 2b + %c3\n"                                 \
        ".popsection\n"                                      \
        :: "i"(__FILE__), "i"(__LINE__), "i"(fl),            \
           "i"(sizeof(struct bug_entry)))

#define BUG() do { __BUG_FLAGS(0); __builtin_unreachable(); } while(0)
#define BUG_ON(c) do { if(unlikely(c)) BUG(); } while(0)

#endif