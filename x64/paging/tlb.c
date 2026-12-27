/* SPDX-License-Identifier: GPL-2.0-only */
#include "tlb.h"
#include <stdint.h>
#include <zos/compile/limits.h>
#include <zos/spinlock.h>
#include <zos/x64/cr4.h>
#include <zos/ipi.h>
#include <zos/mm/buddy.h>

#define TLB_FLUSH_ALL_THRESHOLD 64

void tlb_batch_free_page(tlb_batch_t* b, void* p) {
    *(void**)p = b->free_chain;
    b->free_chain = p;
}

void tlb_batch_add(tlb_batch_t* b, uint64_t virt, uint64_t size) {
    uint64_t vend = virt + size;
    if(virt < b->start) b->start = virt;
    if(vend > b->end) b->end = vend;
    b->needs_flush = true;
    if(!b->all) {
        uint64_t hull = (b->end - b->start) / PAGE_SIZE;
        if(hull >= TLB_FLUSH_ALL_THRESHOLD) b->all = true;
    }
}

void tlb_flush_local(uint64_t start, uint64_t end, bool all) {
    if(!all) {
        for(uint64_t a = start; a < end; a += PAGE_SIZE) {
            __asm__ volatile("invlpg (%0)" :: "r"(a) : "memory");
        }
    } else {
        uint64_t rflags = irqsave();
        uint64_t cr4;
        __asm__ volatile("mov %%cr4, %0" : "=r"(cr4));
        if(!(cr4 & CR4_PGE)) {
            uint64_t cr3;
            __asm__ volatile("mov %%cr3, %0" : "=r"(cr3));
            __asm__ volatile("mov %0, %%cr3" :: "r"(cr3) : "memory");
        } else {
            __asm__ volatile("mov %0, %%cr4" :: "r"(cr4 & ~CR4_PGE) : "memory");
            __asm__ volatile("mov %0, %%cr4" :: "r"(cr4) : "memory");
        }
        irqrestore(rflags);
    }
}

static void tlb_flush(void* arg) {
    tlb_batch_t* b = (tlb_batch_t*)arg;
    tlb_flush_local(b->start, b->end, b->all);
}

void tlb_commit(tlb_batch_t* b) {
    if(b->needs_flush) {
        tlb_flush_local(b->start, b->end, b->all);
        if(ipi_ready()) ipi_call_many(&cpu_online_mask, tlb_flush, b, true);
    }
    void* curr = b->free_chain;
    while(curr != NULL) {
        void* next = *(void**)curr;
        buddy_free(curr, 0);
        curr = next;
    }
    b->free_chain = NULL;
}
