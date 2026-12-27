; SPDX-License-Identifier: CC0-1.0
global lgdt
lgdt:
    lgdt [rdi]

    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov gs, ax
    mov fs, ax
    mov ss, ax 

    push 0x08
    lea rax, [rel .done]
    push rax
    retfq

.done:
    ret
