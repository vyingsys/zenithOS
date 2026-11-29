// SPDX-License-Identifier: GPL-2.0-only
#include "initcall.h"
#include <zos/fb.h>

extern initcall_t __initcall_start[];
extern initcall_t __initcall_end[];

void do_initcalls(void) {
    initcall_t *call;
    for(call = __initcall_start; call < __initcall_end; call++) {
        if(*call) {
            int ret = (*call)();
            if(ret != 0) {
                extern void panic(const char* msg);
                panic("Failed to execute initcall - aborting kernel");
            }
        }
    }
}