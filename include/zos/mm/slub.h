/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef SLUB_MEM_PUBLIC_H
#define SLUB_MEM_PUBLIC_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef union {
    uint64_t raw;
    struct {
        uint16_t freelist;
        uint16_t inuse : 15;
        uint16_t frozen : 1;
        uint16_t cache_id;
        uint16_t gen;
    };
} slub_state_t;

_Static_assert(sizeof(slub_state_t) == 8, "slub_state_t must fit in a CAS");

#define SLAB_POISON (1ULL << 27)

struct kmem_cache;
struct kmem_cache* kmem_cache_create(const char* name, size_t size, uint16_t align, uint64_t flags);
bool kmem_cache_destroy(struct kmem_cache* cache);
void* kmem_cache_alloc(struct kmem_cache* cache);
void kmem_cache_free(struct kmem_cache* cache, void* ptr);
uint16_t kmem_cache_objs_per_slab(struct kmem_cache* cache);
void kfree(void* ptr);
void* kmalloc(size_t size);
int slub_init_global(void);
#ifdef SLUB_STRESS_TEST
    void slub_smp_test(void);
#endif

#endif