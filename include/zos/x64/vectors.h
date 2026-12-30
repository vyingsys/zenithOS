/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef X64_VECTORS_H
#define X64_VECTORS_H

#include <stdint.h>
#include <stdbool.h>

enum {
    VEC_POOL_FIRST = 0x30, VEC_POOL_LAST = 0xDF,
    VEC_LAPIC_TIMER = 0xEF,
    VEC_IPI_HALT = 0xFB, VEC_IPI_CALL = 0xFC, VEC_IPI_RESCHED = 0xFD,
    VEC_LAPIC_ERROR = 0xFE, VEC_SPURIOUS = 0xFF,
};
/* 0xE0..0xEE hole is reserved for internal LVT */

#define VEC_POOL_COUNT (VEC_POOL_LAST - VEC_POOL_FIRST + 1)

static inline bool vec_is_fixed(uint8_t vec) {
    switch(vec) {
        case VEC_LAPIC_TIMER: /* fallthrough */
        case VEC_LAPIC_ERROR: /* fallthrough */
        case VEC_IPI_HALT: /* fallthrough */
        case VEC_IPI_CALL: /* fallthrough */
        case VEC_IPI_RESCHED: /* fallthrough */
        case VEC_SPURIOUS: /* fallthrough */
            return true;
        default:
            return false;
    }
}

_Static_assert(VEC_POOL_LAST < VEC_LAPIC_TIMER, "pool overlaps fixed vectors");
_Static_assert(VEC_POOL_FIRST >= 0x30, "pool overlaps PIC range");
_Static_assert((VEC_IPI_HALT >> 4) > (VEC_LAPIC_TIMER >> 4), "IPIs must be in a superior class than LAPIC Timer");

#endif
