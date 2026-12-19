/* SPDX-License-Identifier: GPL-2.0-only */
#include <stddef.h>
#include "initcall.h"
#include <zos/fb.h>
#include <zos/panic.h>
#include <zos/sys/error.h>

extern const initcall_t __initcall_start[];
extern const initcall_t __initcall_end[];

void do_initcalls(void) {
    const initcall_t *call;
    for(call = __initcall_start; call < __initcall_end; call++) {
        if(call->fn != NULL) {
            printf("\n@i[INIT]: %s", call->name);
            int ret = call->fn();
            if(ret == -ENODEV) {
                printf("\n@w[INIT]: Subsystem %s not available", call->name);
            } else if(ret != 0) {
                printf("\n@f[INIT]: Critical subsystem %s failed init", call->name);
                panic("init: initcall failure");
            }
        }
    }
}
