; SPDX-License-Identifier: GPL-2.0-only
[bits 64]
global syscall_entry
extern syscall_handler

; TODO(SMP/NMI): entry is NOT NMI-safe. Windows in ring 0 with user state:
;   - syscall -> mov rsp,[gs:8]   RSP = user stack; GS = user until swapgs
;   - pop rsp -> sysret           RSP = user stack; GS = user after swapgs
; NMI/#DF have IST; #MC (18) and #DB (1) do NOT. Needs paranoid entry
; (rdmsr GS_BASE instead of trusting CS) + IST for vectors 1 and 18.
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
    ; RSP = user stack while still in ring 0. GS_BASE is the kernel's until the
    ; swapgs below, the user's after it. See TODO(SMP/NMI) above.
    pop rsp

    swapgs

    o64 sysret