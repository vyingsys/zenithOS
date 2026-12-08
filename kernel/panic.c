/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <stdbool.h>
#include <zos/x64/percpu.h>
#include <zos/fb.h>
#include <zos/panic.h>

static bool in_panic = false;

void __attribute__((noreturn)) panic(const char* msg) {
    __asm__ volatile("cli");
    bool old = __atomic_exchange_n(&in_panic, true, __ATOMIC_ACQ_REL);
    if(old) {
        while(1) __asm__ volatile("cli; hlt");
    }
    printf("\n@f[PANIC]: KERNEL PANIC");
    printf("\n@f Error: %s", msg);
    percpu_t* self = get_percpu();
    printf("\n@f Core: %u", self->cpu_id);
    while(1) {
        __asm__ volatile("cli; hlt");
    }
}