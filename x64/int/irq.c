/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <zos/fb.h>
#include <zos/panic.h>
#include <zos/sys/error.h>
#include <zos/irq.h>
#include <zos/lapic.h>
#include <zos/x64/vectors.h>
#include <zos/x64/percpu.h>
#include <zos/panic.h>
#include <zos/x64/rflags.h>
#include <zos/ipi.h>
#include <zos/compile/limits.h>
#include "frame.h"
#include "pic.h"
#include "isr.h"

#define IRQ_VEC_BASE 32
#define IRQ_VEC_COUNT (256 - IRQ_VEC_BASE)
_Static_assert(IRQ_VEC_COUNT == sizeof(irq_stub_table) / sizeof(irq_stub_table[0]), "irq_table size must match irq_stub_table");

static const irq_desc_t* irq_table[IRQ_VEC_COUNT];
static uint32_t irq_unhandled[IRQ_VEC_COUNT];

int irq_register(uint8_t vec, const irq_desc_t* d) {
    if(d == NULL) return -EINVAL;
    if(d->fn == NULL) return -EINVAL;
    if(!vec_is_fixed(vec)) return -EINVAL;
    const irq_desc_t* expected = NULL;
    if(!__atomic_compare_exchange_n(&irq_table[vec - IRQ_VEC_BASE], &expected, d, false, __ATOMIC_RELEASE, __ATOMIC_RELAXED)) {
        return -EEXIST;
    }
    return 0;
}

int irq_alloc(const irq_desc_t* d, uint8_t* out_vec, percpu_t* target) {
    BUG_ON(d == NULL || d->fn == NULL);
    BUG_ON(out_vec == NULL);
    BUG_ON(target == NULL);
    BUG_ON(target->irq_list == NULL);
    BUG_ON(!(read_rflags() & RFLAGS_IF));
    for(uint32_t i = 0; i < VEC_POOL_COUNT; i++) {
        const irq_desc_t* expected = NULL;
        if(__atomic_load_n(&target->irq_list->desc[i], __ATOMIC_RELAXED) != NULL) continue;
        if(!__atomic_compare_exchange_n(&target->irq_list->desc[i], &expected, d, false, __ATOMIC_RELEASE, __ATOMIC_RELAXED)) {
            continue;
        }
        *out_vec = i + VEC_POOL_FIRST;
        return 0;
    }
    return -ENOSPC;
}

static void irq_free_ipi_stub(void* arg) {
    (void)arg;
}

void irq_free(uint8_t vec, percpu_t* target) {
    /* disable_preempt */
    BUG_ON((vec < VEC_POOL_FIRST) || (vec > VEC_POOL_LAST));
    BUG_ON(target == NULL);
    BUG_ON(target->irq_list == NULL);
    BUG_ON(!(read_rflags() & RFLAGS_IF));
    const irq_desc_t* old = __atomic_exchange_n(&target->irq_list->desc[vec - VEC_POOL_FIRST], NULL, __ATOMIC_ACQ_REL);
    if(old == NULL) panic("irq: double vec free");
    if(target != get_percpu()) {
        BUG_ON(ipi_call(target->cpu_id, irq_free_ipi_stub, NULL) < 0);
    }
    /* enable_preempt */
}

int irq_alloc_block(const irq_desc_t* const* descs, uint32_t count, percpu_t* target, uint8_t* out_base) {
    BUG_ON(count == 0);
    BUG_ON(count > 32);
    BUG_ON((count & (count - 1)) != 0);
    BUG_ON(target == NULL);
    BUG_ON(target->irq_list == NULL);
    BUG_ON(out_base == NULL);
    for(uint32_t i = 0; i < count; i++) {
        BUG_ON(descs == NULL || descs[i] == NULL || descs[i]->fn == NULL);
    }
    for(uint32_t base = U32_ALIGN_UP(VEC_POOL_FIRST, count); (base + count - 1) <= VEC_POOL_LAST; base += count) {
        uint32_t i;
        for(i = 0; i < count; i++) {
            uint32_t slot = base + i - VEC_POOL_FIRST;
            const irq_desc_t* expected = NULL;
            if(!__atomic_compare_exchange_n(&target->irq_list->desc[slot], &expected, descs[i], false, __ATOMIC_RELEASE, __ATOMIC_RELAXED)) {
                break;
            }
        }
        if(i == count) {
            *out_base = base;
            return 0;
        } else {
            while(i-- > 0) {
                uint32_t slot = base + i - VEC_POOL_FIRST;
                __atomic_store_n(&target->irq_list->desc[slot], NULL, __ATOMIC_RELEASE);
            }
        }
    }
    return -ENOSPC;
}

void irq_handler(interrupt_frame* frame) {
    uint64_t vec = frame->int_no;
    if((vec < 32) || (vec > 255)) panic("irq: received exception as irq");
    if(((vec >= MASTER_VECTOR_MAP) && (vec <= (SLAVE_VECTOR_MAP + 7))) || vec == VEC_SPURIOUS) return;
    const irq_desc_t* d = NULL;
    percpu_t* self = get_percpu();
    if((vec >= VEC_POOL_FIRST) && (vec <= VEC_POOL_LAST)) {
        d = __atomic_load_n(&self->irq_list->desc[vec - VEC_POOL_FIRST], __ATOMIC_ACQUIRE);
    } else d = __atomic_load_n(&irq_table[vec - IRQ_VEC_BASE], __ATOMIC_ACQUIRE);
    if(d == NULL) {
        uint32_t prev = __atomic_fetch_add(&irq_unhandled[vec - IRQ_VEC_BASE], 1, __ATOMIC_RELAXED);
        if(prev == 0) printf("\n@w[IRQ]: Vector %u unhandled on core %u", vec, self->cpu_id);
    } else {
        d->fn(frame, d->ctx);
    }
    lapic_eoi();
}
