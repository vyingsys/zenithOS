/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef INITCALL_H
#define INITCALL_H

#define __init __attribute__((__section__(".init.text")))

typedef struct {
    int (*fn)(void);
    const char* name;
} initcall_t;

#define __initcall(fn, id) \
    static const initcall_t __initcall_##fn##_##id \
    __attribute__((__used__, __section__(".initcall" #id ".init"))) = { fn, #fn }


#define pure_initcall(fn)           __initcall(fn, 0)
#define core_initcall(fn)           __initcall(fn, 1)
#define postcore_initcall(fn)       __initcall(fn, 2)
#define arch_initcall(fn)           __initcall(fn, 3)
#define subsys_initcall(fn)         __initcall(fn, 4)
#define fs_initcall(fn)             __initcall(fn, 5)
#define device_initcall(fn)         __initcall(fn, 6)
#define late_initcall(fn)           __initcall(fn, 7)

void do_initcalls(void);

#endif // INITCALL_H