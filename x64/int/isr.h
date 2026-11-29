/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef ISR_H
#define ISR_H

#include <stdint.h>

typedef struct interrupt_frame {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t int_no, err_code;
    uint64_t rip, cs, rflags, rsp, ss;
} __attribute__((packed)) interrupt_frame;

extern void isr0(void);   // Division By Zero
extern void isr1(void);   // Debug
extern void isr2(void);   // Non Maskable Interrupt
extern void isr3(void);   // Breakpoint
extern void isr4(void);   // Overflow
extern void isr5(void);   // Bound Range Exceeded
extern void isr6(void);   // Invalid Opcode
extern void isr7(void);   // Device Not Available
extern void isr8(void);   // Double Fault
extern void isr9(void);   // Coprocessor Segment Overrun
extern void isr10(void);  // Invalid TSS
extern void isr11(void);  // Segment Not Present
extern void isr12(void);  // Stack-Segment Fault
extern void isr13(void);  // General Protection Fault
extern void isr14(void);  // Page Fault
extern void isr15(void);  // Reserved
extern void isr16(void);  // x87 Floating-Point Exception
extern void isr17(void);  // Alignment Check
extern void isr18(void);  // Machine Check
extern void isr19(void);  // SIMD Floating-Point Exception
extern void isr20(void);  // Virtualization Exception
extern void isr21(void);  // Control Protection Exception
extern void isr22(void);  // Reserved
extern void isr23(void);  // Reserved
extern void isr24(void);  // Reserved
extern void isr25(void);  // Reserved
extern void isr26(void);  // Reserved
extern void isr27(void);  // Reserved
extern void isr28(void);  // Hypervisor Injection Exception
extern void isr29(void);  // VMM Communication Exception
extern void isr30(void);  // Security Exception
extern void isr31(void);  // Reserved

extern void* irq_stub_table[224];

#endif