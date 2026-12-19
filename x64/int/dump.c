/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <zos/fb.h>
#include "frame.h"
#include "dump.h"

void dump_frame(const interrupt_frame* frame) {
    uint64_t cr0, cr2, cr3, cr4;
    __asm__ volatile("mov %%cr0, %0" : "=r"(cr0));
    __asm__ volatile("mov %%cr2, %0" : "=r"(cr2));
    __asm__ volatile("mov %%cr3, %0" : "=r"(cr3));
    __asm__ volatile("mov %%cr4, %0" : "=r"(cr4));
    printf("\n@f VECTOR: %x - ERR: %x", frame->int_no, frame->err_code);
    printf("\n@f RIP: %16x - CS: %16x - RFLAGS: %16x - SS: %16x", frame->rip, frame->cs, frame->rflags, frame->ss);
    printf("\n@f RAX: %16x - RBX: %16x - RCX: %16x - RDX: %16x", frame->rax, frame->rbx, frame->rcx, frame->rdx);
    printf("\n@f RSI: %16x - RDI: %16x - RBP: %16x - RSP: %16x", frame->rsi, frame->rdi, frame->rbp, frame->rsp);
    printf("\n@f  R8: %16x -  R9: %16x - R10: %16x - R11: %16x", frame->r8, frame->r9, frame->r10, frame->r11);
    printf("\n@f R12: %16x - R13: %16x - R14: %16x - R15: %16x", frame->r12, frame->r13, frame->r14, frame->r15);
    printf("\n@f CR0: %16x - CR2: %16x - CR3: %16x - CR4: %16x", cr0, cr2, cr3, cr4);
}
