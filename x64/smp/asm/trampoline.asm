; SPDX-License-Identifier: GPL-2.0-only
DEFAULT ABS
org 0x8000
[bits 16]
global trampoline

trampoline:
    cli
    mov ax, 0x1
    or [trampoline_status], ax
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    o32 lgdt [gdt_desc]

    mov eax, cr0
    or eax, 1
    mov cr0, eax

    jmp dword 0x08:protected32_entry

[bits 32]
protected32_entry:
    mov eax, 0x2
    or [trampoline_status], eax
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov eax, [trampoline_cr3]
    mov cr3, eax

    mov eax, cr4
    or eax, 0x20
    mov cr4, eax

    mov ecx, 0xC0000080
    rdmsr
    or eax, 1 << 8
    or eax, 1 << 11
    wrmsr

    mov eax, cr0
    or eax, 1 << 31
    mov cr0, eax

    jmp 0x18:long64_entry

[bits 64]
long64_entry:
    mov rax, 0x4
    or [trampoline_status], rax
    mov rsp, [trampoline_stack]
    mov rdi, [trampoline_percpu]
    mov rax, [trampoline_cr0]
    mov cr0, rax
    mov rax, [trampoline_cr4]
    mov cr4, rax
    mov ecx, 0xC0000080
    mov eax, [trampoline_efer]
    wrmsr
    mov rax, [trampoline_entry]
    xor ebp, ebp
    push 0
    jmp rax

align 8
gdt_start:
        dq 0
        dq 0x00CF9A000000FFFF
        dq 0x00CF92000000FFFF
        dq 0x00AF9A000000FFFF
gdt_end:
gdt_desc:
    dw gdt_end - gdt_start - 1
    dd gdt_start

global trampoline_mailbox
trampoline_mailbox:

trampoline_cr3: dq 0
trampoline_cr0: dq 0
trampoline_cr4: dq 0
trampoline_efer: dq 0
trampoline_stack: dq 0
trampoline_percpu: dq 0
trampoline_entry: dq 0
trampoline_status: dq 0

global trampoline_end
trampoline_end:
