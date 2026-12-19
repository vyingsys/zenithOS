; SPDX-License-Identifier: GPL-2.0-only
section .text

extern exception_handler
extern irq_handler
; extern preempt_check

%macro ISR_NOERRCODE 1
global isr%1
isr%1:
    push 0
    push %1
    jmp isr_stub
%endmacro

%macro ISR_ERRCODE 1
global isr%1
isr%1:
    push %1
    jmp isr_stub
%endmacro

ISR_NOERRCODE 0     ; Division By Zero
ISR_NOERRCODE 1     ; Debug
ISR_NOERRCODE 2     ; Non Maskable Interrupt
ISR_NOERRCODE 3     ; Breakpoint
ISR_NOERRCODE 4     ; Overflow
ISR_NOERRCODE 5     ; Bound Range Exceeded
ISR_NOERRCODE 6     ; Invalid Opcode
ISR_NOERRCODE 7     ; Device Not Available
ISR_ERRCODE   8     ; Double Fault
ISR_NOERRCODE 9     ; Coprocessor Segment Overrun
ISR_ERRCODE   10    ; Invalid TSS
ISR_ERRCODE   11    ; Segment Not Present
ISR_ERRCODE   12    ; Stack-Segment Fault
ISR_ERRCODE   13    ; General Protection Fault
ISR_ERRCODE   14    ; Page Fault
ISR_NOERRCODE 15    ; Reserved
ISR_NOERRCODE 16    ; x87 Floating-Point Exception
ISR_ERRCODE   17    ; Alignment Check
ISR_NOERRCODE 18    ; Machine Check
ISR_NOERRCODE 19    ; SIMD Floating-Point Exception
ISR_NOERRCODE 20    ; Virtualization Exception
ISR_ERRCODE   21    ; Control Protection Exception
ISR_NOERRCODE 22    ; Reserved
ISR_NOERRCODE 23    ; Reserved
ISR_NOERRCODE 24    ; Reserved
ISR_NOERRCODE 25    ; Reserved
ISR_NOERRCODE 26    ; Reserved
ISR_NOERRCODE 27    ; Reserved
ISR_NOERRCODE 28    ; Hypervisor Injection Exception
ISR_ERRCODE   29    ; VMM Communication Exception
ISR_ERRCODE   30    ; Security Exception
ISR_NOERRCODE 31    ; Reserved

global isr_stub
isr_stub:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    ; cs is at offset 15*8 + 2*8 + 8 = 144 (see interrupt_frame).
    ; TODO(SMP/NMI): trusting CS is wrong for vectors 1, 2, 8, 18: they can
    ; arrive between syscall and swapgs. Use paranoid entry there.
    test qword [rsp + 144], 3
    jz .from_kernel
    swapgs

.from_kernel:
    mov rdi, rsp
    mov rbx, rsp
    and rsp, -16
    cld
    call exception_handler
    mov rsp, rbx

    test qword [rsp + 144], 3
    jz .to_kernel
    swapgs

.to_kernel:
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax

    add rsp, 16
    iretq

global irq_stub
irq_stub:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    test qword [rsp + 144], 3
    jz .from_kernel
    swapgs

.from_kernel:
    mov rdi, rsp
    mov rbx, rsp
    and rsp, -16
    cld
    call irq_handler
    mov rsp, rbx

    ; TODO(sched): call preempt_check() here. rsp is still the frame pointer
    ; (rbx == rsp): keep the stack 16-byte aligned (and rsp, -16), cld, and
    ; restore rsp from rbx afterwards, unless the switch changes stacks.
    ; and rsp, -16
    ; cld
    ; call preempt_check
    ; mov rsp, rbx
    
    test qword [rsp + 144], 3
    jz .to_kernel
    swapgs

.to_kernel:
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax

    add rsp, 16
    iretq

%macro IRQ_NOERRCODE 1
irq_s%1:
    push 0
    push (32 + %1)
    jmp irq_stub
%endmacro

%assign irq_num 0
%rep 224
    IRQ_NOERRCODE irq_num
%assign irq_num irq_num+1
%endrep

section .rodata
align 8
global irq_stub_table
irq_stub_table:
%assign i 0
%rep 224
    dq irq_s%+i
%assign i i+1
%endrep
