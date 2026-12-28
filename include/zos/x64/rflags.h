/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef X64_RFLAGS_H
#define X64_RFLAGS_H

#define RFLAGS_IF (1ULL << 9)

static inline uint64_t read_rflags() {
    uint64_t rflags;
    __asm__ volatile("pushfq; popq %0" : "=r"(rflags) :: "memory");
    return rflags;
}

#endif