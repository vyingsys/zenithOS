/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __INTERNAL_COMPILE_LIMITS_H
#define __INTERNAL_COMPILE_LIMITS_H

#define KERNEL_STACK_SIZE (16 * 1024)
#define PAGE_SIZE 0x1000
#define PAGE_SIZE_2MB 0x200000
#define PAGE_SIZE_1G 0x40000000ULL

#define PAGE_ALIGN(addr) ((addr) & ~(PAGE_SIZE - 1))
#define PAGE_ALIGN_UP(addr) (((addr) + (PAGE_SIZE - 1)) & ~(PAGE_SIZE - 1))
#define PAGE_ALIGN_2MB(addr) ((addr) & ~(PAGE_SIZE_2MB - 1))
#define PAGE_ALIGN_UP_2MB(addr) (((addr) + (PAGE_SIZE_2MB - 1)) & ~(PAGE_SIZE_2MB - 1))
#define U16_ALIGN(addr, align) \
    ((uint16_t)((addr) & ~((uint16_t)(align) - 1)))
#define U16_ALIGN_UP(addr, align) \
    ((uint16_t)(((addr) + ((uint16_t)(align) - 1)) & ~((uint16_t)(align) - 1)))
#define U32_ALIGN(addr, align) \
    ((uint32_t)((addr) & ~((uint32_t)(align) - 1)))
#define U32_ALIGN_UP(addr, align) \
    ((uint32_t)(((addr) + ((uint32_t)(align) - 1)) & ~((uint32_t)(align) - 1)))
#define U64_ALIGN(addr, align) \
    ((uint64_t)((addr) & ~((uint64_t)(align) - 1)))
#define U64_ALIGN_UP(addr, align) \
    ((uint64_t)(((addr) + ((uint64_t)(align) - 1)) & ~((uint64_t)(align) - 1)))

#define MAX_BUDDY_ORDER 20

#endif