; SPDX-License-Identifier: GPL-2.0-only
[bits 64]
global syscall_entry
extern syscall_handler
syscall_entry:
    swapgs
    mov [gs:16], rsp
    mov rsp, [gs:8]
    push qword [gs:16]
    push r11         
    push rcx          
    push rax          
    push rdi          
    push rsi          
    push rdx          
    push r10          
    push r8           
    push r9
    mov rcx, rdx
    mov rdx, rsi
    mov rsi, rdi
    mov rdi, rax

    call syscall_handler

    pop r9
    pop r8
    pop r10
    pop rdx
    pop rsi
    pop rdi
    add rsp, 8
    pop rcx
    pop r11
    pop rsp

    swapgs

    o64 sysret