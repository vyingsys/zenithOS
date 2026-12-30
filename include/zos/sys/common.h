#ifndef SYS_COMMON_H
#define SYS_COMMON_H

#include <stddef.h>

#define container_of(ptr, type, member) ({ \
        typeof(ptr) __ptr = (ptr); \
        _Static_assert(__builtin_types_compatible_p(typeof(*(ptr)), typeof(((type *)0)->member)), "types are not compatible"); \
        ((type *)((char *)__ptr - offsetof(type, member)));   \
    })

#endif