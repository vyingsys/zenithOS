/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef X64_PAGING_TLB_BATCH_H
#define X64_PAGING_TLB_BATCH_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef struct {
    uint64_t start;
    uint64_t end;
    bool all;
    bool needs_flush;
    void* free_chain;
} tlb_batch_t;

#define TLB_BATCH_INIT { .start = ~0ULL, .end = 0, .all = false, .needs_flush = false, .free_chain = NULL }

void tlb_batch_add(tlb_batch_t* b, uint64_t virt, uint64_t size);
void tlb_batch_free_page(tlb_batch_t* b, void* p);
void tlb_commit(tlb_batch_t* b);
void tlb_flush_local(uint64_t start, uint64_t end, bool all);

#endif