; SPDX-License-Identifier: GPL-2.0-only
DEFAULT ABS
[bits 16]
global trampoline

trampoline:
    cli
    mov ax, cs
    mov ds, ax
    mov ax, 0x1
    or [trampoline_status], ax
    xor ax, ax
    mov es, ax
    mov ss, ax
    xor ebx, ebx
    mov ebx, cs
    shl ebx, 4
    mov eax, ebx
    add eax, gdt_start
    mov [gdt_desc + 2], eax
    o32 lgdt [gdt_desc]

    mov eax, ebx
    add eax, protected32_entry
    mov [pm_ptr], eax
    mov eax, ebx
    add eax, long64_entry
    mov [lm_ptr], eax

    mov eax, cr0
    or eax, 1
    mov cr0, eax

    jmp far dword [pm_ptr]

[bits 32]
protected32_entry:
    mov ax, 0x10
    mov es, ax
    mov ds, ax
    mov ss, ax
    mov eax, 0x2
    or [ebx + trampoline_status], eax
    mov eax, [ebx + trampoline_cr3]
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

    jmp far dword [ebx + lm_ptr]

[bits 64]
long64_entry:
    mov rax, 0x4
    or [rel trampoline_status], rax
    mov rsp, [rel trampoline_stack]
    mov rdi, [rel trampoline_percpu]
    mov rax, [rel trampoline_cr0]
    mov cr0, rax
    mov rax, [rel trampoline_cr4]
    mov cr4, rax
    xor edx, edx
    mov ecx, 0xC0000080
    mov eax, [rel trampoline_efer]
    wrmsr
    mov rax, [rel trampoline_entry]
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

pm_ptr:
    dd protected32_entry
    dw 0x08

lm_ptr:
    dd long64_entry
    dw 0x18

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
