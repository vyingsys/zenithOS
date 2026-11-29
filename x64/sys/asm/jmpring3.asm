; SPDX-License-Identifier: GPL-2.0-only
[bits 64]
section .text
global jump_to_ring3

jump_to_ring3:
    mov ax, 0x23
    mov ds, ax
    mov es, ax
    mov fs, ax

    push qword 0x23
    push rsi
    push 0x202
    push 0x2B
    push rdi

    swapgs
    iretq