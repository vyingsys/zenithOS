// SPDX-License-Identifier: GPL-2.0-only
#include <stddef.h>
#include <zos/irq.h>
#include <zos/int.h>
#include <zos/panic.h>
#include "internal_flags.h"
#include "gdt.h"
#include "tss.h"
#include <x64/sys/msr.h>
#include "idt.h"
#include "isr.h"
#include "pic.h"
#include <zos/fb.h>
#include <zos/x64/percpu.h>

static irq_handler_t irq_table[224];

typedef enum {
    CPU_INITIALISED = 0x1
} cpu_flags_e;

void interrupts_init(percpu_t* cpu) {
    if(cpu->flags & CPU_INITIALISED) return;
    gdt_init_table(cpu->cpu_id);
    gdt_load(cpu);
    msr_init(cpu);
    idt_init();
    idt_load();
    pic_init();
    cpu->flags = CPU_INITIALISED;
    printf("\n@s[INT]@t: Setup on core %d", cpu->cpu_id);
}

void interrupts_init_ap(percpu_t* cpu) {
    if(cpu->flags & CPU_INITIALISED) return;
    gdt_init_table(cpu->cpu_id);
    gdt_load(cpu);
    msr_init(cpu);
    idt_load();
    cpu->flags = CPU_INITIALISED;
    printf("\n@s[INT]@t: Setup on core %d", cpu->cpu_id);
}

/* IRQ Dispatcher */
void irq_install_handler(uint8_t vector, irq_handler_t handler) {
    if(vector < 32) {
        printf("\n@f[IRQ - FATAL]: irq_install_handler CALLED WITH VECTOR WITHIN CPU EXCEPTION RANGE, ABORTING.");
        return;
    }
    if(handler == NULL) {
        printf("\n@w[IRQ - WARN]: Handler is NULL");
    }
    irq_table[vector - 32] = handler;
}

void irq_handler(interrupt_frame *frame) {
    panic("RECEIVED IRQ WHILE SYSTEM IS UNSTABLE - CAN NOT SEND EOI");
    if(frame->int_no < 32) {
        panic("RECEIVED EXCEPTION AS IRQ");
    }
    uint8_t vector = frame->int_no - 32;
    if(irq_table[vector] == NULL) {
        printf("\n@w[IRQ - WARN]: Handler is NULL, VEC: %x", frame->int_no - 32);
        // lapic_eoi();
        return;
    }
    irq_table[vector](frame);
    // lapic_eoi();
}

/* Exception Handlers */
/* Panic "exception" */
static void kpanic(const char* msg) {
    __asm__ volatile("cli");
    #ifdef VERBOSE_CRASH_OUTPUT
    percpu_t* self;
    __asm__ volatile("movq %%gs:0, %0" : "=r"(self));
    printf("\n@a[ABORT]: KERNEL PANIC ON CORE %d", self->cpu_id);
    printf("\n@a  The kernel has encountered a fault error that has triggered the ABORT signal.");
    printf("\n@a  ERROR: %s", msg);
    printf("\n@a  KERNEL CANNOT RECOVER - ABORTING.");
    #else
    printf("\n@a[ABORT]: Kernel aborted");
    printf("\n@a  Error: %s", msg);
    #endif
    while(1) __asm__ volatile("cli; hlt");
}

void panic(const char* msg) {
    kpanic(msg);
    __builtin_unreachable();
}

void de_handler(interrupt_frame *frame) {
    uint64_t cr2, cr3, cr4;
    __asm__ volatile("mov %%cr2, %0" : "=r"(cr2));
    __asm__ volatile("mov %%cr3, %0" : "=r"(cr3));
    __asm__ volatile("mov %%cr4, %0" : "=r"(cr4));
    printf("\n@f  RIP: %x\n  CS: %x\n  SS: %x", frame->rip, frame->cs, frame->ss);
    printf("\n@f  CR2: %x\n  CR3: %x\n  CR4: %x", cr2, cr3, cr4);
    printf("\n@f  VEC: %x\n  ERR: %x", frame->int_no, frame->err_code);
}

void df_handler(interrupt_frame *frame) {
    uint64_t cr2, cr3, cr4;
    __asm__ volatile("mov %%cr2, %0" : "=r"(cr2));
    __asm__ volatile("mov %%cr3, %0" : "=r"(cr3));
    __asm__ volatile("mov %%cr4, %0" : "=r"(cr4));
    uint64_t rax, rbx, rcx, rdx, rsi, rdi, rbp, rsp, r8, r9, r10, r11, r12, r13, r14, r15;
    asm volatile("mov %%rax, %0" : "=r"(rax));
    asm volatile("mov %%rbx, %0" : "=r"(rbx));
    asm volatile("mov %%rcx, %0" : "=r"(rcx));
    asm volatile("mov %%rdx, %0" : "=r"(rdx));
    asm volatile("mov %%rsi, %0" : "=r"(rsi));
    asm volatile("mov %%rdi, %0" : "=r"(rdi));
    asm volatile("mov %%rbp, %0" : "=r"(rbp));
    asm volatile("mov %%rsp, %0" : "=r"(rsp));
    asm volatile("mov %%r8,  %0" : "=r"(r8));
    asm volatile("mov %%r9,  %0" : "=r"(r9));
    asm volatile("mov %%r10, %0" : "=r"(r10));
    asm volatile("mov %%r11, %0" : "=r"(r11));
    asm volatile("mov %%r12, %0" : "=r"(r12));
    asm volatile("mov %%r13, %0" : "=r"(r13));
    asm volatile("mov %%r14, %0" : "=r"(r14));
    asm volatile("mov %%r15, %0" : "=r"(r15));
    printf("\n@a[EXCEPTION]: FATAL - SYSTEM REACHED CRITICAL CHECKPOINT, DUMPING REGISTERS");
    printf("\n@a  RIP: %x\n  CS: %x\n  SS: %x", frame->rip, frame->cs, frame->ss);
    printf("\n@a  CR2: %x\n  CR3: %x\n  CR4: %x", cr2, cr3, cr4);
    printf("\n@a  RSP: %x\n  VEC: %x\n  ERR: %x", frame->rsp, frame->int_no, frame->err_code);
    printf("\n@a  RAX: %16x | RBX: %16x | RCX: %16x", rax, rbx, rcx);
    printf("\n@a  RDX: %16x | RSI: %16x | RDI: %16x", rdx, rsi, rdi);
    printf("\n@a  RBP: %16x | RSP: %16x", rbp, rsp);
    printf("\n@a  R8 : %16x | R9 : %16x | R10: %16x", r8, r9, r10);
    printf("\n@a  R11: %16x | R12: %16x | R13: %16x", r11, r12, r13);
    printf("\n@a  R14: %16x | R15: %16x", r14, r15);
    uint64_t* stack = (uint64_t*)frame->rsp;
    printf("\n@a[STACK TRACE]:");
    for(int i = 0; i < 12; i++) {
        printf("\n@a  [RSP+%d]: %x", i * 8, stack[i]);
    }
}

void pf_handler(interrupt_frame *frame) {
    uint64_t cr2, cr3, cr4;
    __asm__ volatile("mov %%cr2, %0" : "=r"(cr2));
    __asm__ volatile("mov %%cr3, %0" : "=r"(cr3));
    __asm__ volatile("mov %%cr4, %0" : "=r"(cr4));
    printf("\n@f  RIP: %x\n  CS: %x\n  SS: %x", frame->rip, frame->cs, frame->ss);
    printf("\n@f  CR2: %x\n  CR3: %x\n  CR4: %x", cr2, cr3, cr4);
    printf("\n@f  VEC: %x\n  ERR: %x", frame->int_no, frame->err_code);
    printf(" (%s, %s, %s)", 
             (frame->err_code & (1 << 0)) ? "Privilege Violation" : "Page NOT present",
             (frame->err_code & (1 << 1)) ? "Write" : "Read",
             (frame->err_code & (1 << 2)) ? "User(Ring 3)" : "Supervisor(Ring 0)");
    if(frame->err_code & (1 << 4)) {
       printf("\n@fNOTE: FAILED FETCH OF INSTRUCTION (EXEC)");
    }
}

void gp_handler(interrupt_frame *frame) {
    uint64_t cr2, cr3, cr4;
    __asm__ volatile("mov %%cr2, %0" : "=r"(cr2));
    __asm__ volatile("mov %%cr3, %0" : "=r"(cr3));
    __asm__ volatile("mov %%cr4, %0" : "=r"(cr4));
    printf("\n@f  RIP: %x\n  CS: %x\n  SS: %x", frame->rip, frame->cs, frame->ss);
    printf("\n@f  CR2: %x\n  CR3: %x\n  CR4: %x", cr2, cr3, cr4);
    printf("\n@f  RSP: %x\n  VEC: %x\n  ERR: %x", frame->rsp, frame->int_no, frame->err_code);
    uint64_t* stack = (uint64_t*)frame->rsp;
    printf("\n[STACK TRACE]:");
    for(int i = 0; i < 12; i++) {
        printf("\n@f  [RSP+%d]: %x", i * 8, stack[i]);
    }
}

typedef struct {
    const char* name;
    void (*extra_dump)(interrupt_frame* frame);
} exception_entry_t;
static const exception_entry_t exceptions[32] = {
    [0]  = { "DIVIDE ERROR",                    de_handler },
    [1]  = { "DEBUG EXCEPTION",                 NULL },
    [2]  = { "NON-MASKABLE INTERRUPT",          NULL },
    [3]  = { "BREAKPOINT",                      NULL },
    [4]  = { "OVERFLOW",                        NULL },
    [5]  = { "BOUND RANGE EXCEEDED",            NULL },
    [6]  = { "INVALID OPCODE",                  NULL },
    [7]  = { "DEVICE NOT AVAILABLE/x87",        NULL },
    [8]  = { "DOUBLE FAULT",                    df_handler },
    [9]  = { "COPROCESSOR SEGMENT OVERRUN",     NULL },
    [10] = { "INVALID TASK STATE SEGMENT",      NULL },
    [11] = { "SEGMENT NOT PRESENT",             NULL },
    [12] = { "STACK SEGMENT FAULT",             NULL },
    [13] = { "GENERAL PROTECTION FAULT",        gp_handler },
    [14] = { "PAGE FAULT",                      pf_handler },
    [15] = { "RESERVED",                        NULL},
    [16] = { "x87 FLOATING-POINT EXCEPTION",    NULL},
    [17] = { "ALIGNMENT CHECK",                 NULL},
    [18] = { "MACHINE CHECK",                   NULL},
    [19] = { "SIMD FLOATING-POINT EXCEPTION",   NULL},
    [20] = { "VIRTUALIZATION EXCEPTION",        NULL},
    [21] = { "CONTROL PROTECTION EXCEPTION",    NULL},
    [22] = { "RESERVED",                        NULL},
    [23] = { "RESERVED",                        NULL},
    [24] = { "RESERVED",                        NULL},
    [25] = { "RESERVED",                        NULL},
    [26] = { "RESERVED",                        NULL},
    [27] = { "RESERVED",                        NULL},
    [28] = { "HYPERVISOR INJECTION EXCEPTION",  NULL},
    [29] = { "VMM COMMUNICATION EXCEPTION",      NULL},
    [30] = { "SECURITY EXCEPTION",              NULL},
    [31] = { "RESERVED",                        NULL},
};

void exception_handler(interrupt_frame *frame) {
    percpu_t* self = get_percpu();

    uint64_t vec = frame->int_no;
    const char* name = (vec < 32 && exceptions[vec].name) ? exceptions[vec].name : "RESERVED/UNKNOWN";
    __asm__ volatile("cli");
    printf("\n@f[EXCEPTION]: CAUGHT %s ON CORE %d", name, self->cpu_id);
    if(vec < 32 && exceptions[vec].extra_dump) {
        exceptions[vec].extra_dump(frame);
    }

    while(1) __asm__ volatile("hlt");
}