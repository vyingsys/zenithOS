/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef SYSCALL_H
#define SYSCALL_H

#include <stdint.h>

#define SYSCALL_WRITE 1 /* Framebuffer */
#define SYSCALL_READ 2 /* Disk */
#define SYSCALL_WRITE_DISK 3 /* Disk*/
#define SYSCALL_JMPRING0 4 /* Temporary jmp back to ring 0, needs special asm routine */

uint64_t syscall_handler(uint64_t number, uint64_t a1, uint64_t a2, uint64_t a3);

#endif