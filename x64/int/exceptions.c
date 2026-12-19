/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <zos/panic.h>
#include <zos/fb.h>
#include <zos/x64/percpu.h>
#include <zos/sys/bug.h>
#include "dump.h"
#include "frame.h"

static bool bp_handler(interrupt_frame* frame) {
    printf("\n@w[BREAKPOINT]: REACHED! RIP: %16x", frame->rip);
    return true;
}

static void pf_decode(const interrupt_frame* frame) {
    uint64_t err = frame->err_code;
    printf("\n@fDECODE:");
    if(err & 1) {
        printf("\n@f - PROTECTION VIOLATION");
    } else printf("\n@f - PAGE NOT PRESENT");
    if(err & 2) {
        printf("\n@f - WRITE");
    } else printf("\n@f - READ");
    if(err & 4) {
        printf("\n@f - USER (Ring 3)");
    } else {
        printf("\n@f - SUPERVISOR (Ring 0)");
    }
    if(err & 8) printf("\n@f - VIOLATION OF RESERVED BIT");
    if(err & 16) printf("\n@f - ON FETCH OF INSTRUCTION");
}

extern const struct bug_entry __start___bug_table[], __stop___bug_table[];

static const struct bug_entry *find_bug(uintptr_t rip) {
    for(const struct bug_entry *b = __start___bug_table; b < __stop___bug_table; b++) {
        if((uintptr_t)&b->addr_disp + b->addr_disp == rip) return b;
    }
    return NULL;
}

static bool ud_handler(interrupt_frame* frame) {
    if((frame->cs & 3) != 0) {
        return false;
    }
    const struct bug_entry *b = find_bug(frame->rip);
    if(!b) return false;
    const char *file = (const char *)((uintptr_t)&b->file_disp + b->file_disp);
    printf("\n@a[BUG]: Found BUG!\n File: %s\n Line: %d", file, b->line);
    return false;
}

typedef struct {
    const char* name;
    bool (*handler)(interrupt_frame* frame);
    void (*decode)(const interrupt_frame* frame);
} exception_entry_t;

static const exception_entry_t exceptions[32] = {
    [0]  = {"DIVIDE ERROR"},
    [1]  = {"DEBUG EXCEPTION"},
    [2]  = {"NON-MASKABLE INTERRUPT"},
    [3]  = {"BREAKPOINT", bp_handler},
    [4]  = {"OVERFLOW"},
    [5]  = {"BOUND RANGE EXCEEDED"},
    [6]  = {"INVALID OPCODE", ud_handler},
    [7]  = {"DEVICE NOT AVAILABLE/x87"},
    [8]  = {"DOUBLE FAULT"},
    [9]  = {"COPROCESSOR SEGMENT OVERRUN"},
    [10] = {"INVALID TASK STATE SEGMENT"},
    [11] = {"SEGMENT NOT PRESENT"},
    [12] = {"STACK SEGMENT FAULT"},
    [13] = {"GENERAL PROTECTION FAULT"},
    [14] = {"PAGE FAULT", NULL, pf_decode},
    [15] = {"RESERVED"},
    [16] = {"x87 FLOATING-POINT EXCEPTION"},
    [17] = {"ALIGNMENT CHECK"},
    [18] = {"MACHINE CHECK"},
    [19] = {"SIMD FLOATING-POINT EXCEPTION"},
    [20] = {"VIRTUALIZATION EXCEPTION"},
    [21] = {"CONTROL PROTECTION EXCEPTION"},
    [22] = {"RESERVED"},
    [23] = {"RESERVED"},
    [24] = {"RESERVED"},
    [25] = {"RESERVED"},
    [26] = {"RESERVED"},
    [27] = {"RESERVED"},
    [28] = {"HYPERVISOR INJECTION EXCEPTION"},
    [29] = {"VMM COMMUNICATION EXCEPTION"},
    [30] = {"SECURITY EXCEPTION"},
    [31] = {"RESERVED"},
};

void exception_handler(interrupt_frame* frame) {
    if(frame->int_no >= 32) {
        panic("exception: received exception on vector >= 32");
    }
    const exception_entry_t* entry = &exceptions[frame->int_no];
    if(entry->handler != NULL) {
        if(entry->handler(frame)) {
            return;
        }
    }
    uint16_t id = get_percpu()->cpu_id;
    panic_begin();
    printf("\n@f[EXCEPTION]: CAUGHT %s ON CORE %u", entry->name, id);
    dump_frame(frame);
    if(entry->decode != NULL) {
        entry->decode(frame);
    }
    panic_end(entry->name);
}
