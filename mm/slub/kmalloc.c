/* SPDX-License-Identifier: GPL-2.0-only */
#include "kmem_internal.h"
#include <zos/rng.h>
#include <zos/fb.h>
#include <zos/sys/error.h>

#define KMALLOC_CACHE_COUNT 9
static const size_t kmalloc_sizes[KMALLOC_CACHE_COUNT] = {8, 16, 32, 64, 128, 256, 512, 1024, 2048};
static kmem_cache_t *kmalloc_caches[KMALLOC_CACHE_COUNT];
static const char *const kmalloc_names[KMALLOC_CACHE_COUNT] = {
    "kmalloc-8",   "kmalloc-16",  "kmalloc-32",   "kmalloc-64",   "kmalloc-128",
    "kmalloc-256", "kmalloc-512", "kmalloc-1024", "kmalloc-2048"
};

static bool initialised = false;
int slub_init_global(void) {
    if(initialised == true) return -EEXIST;
    if(slub_pool_init() < 0) return -ENOMEM;
    for(int i = 0; i < KMALLOC_CACHE_COUNT; i++) {
        kmalloc_caches[i] = kmem_cache_create(kmalloc_names[i], kmalloc_sizes[i], 16, 0);
        if(kmalloc_caches[i] == NULL) {
            for(int q = 0; q < i; q++) {
                kmem_cache_destroy(kmalloc_caches[q]);
                kmalloc_caches[q] = NULL;
            }
            slub_pool_release();
            return -ENOMEM;
        }
    }
    printf("\n@s[SLUB]: Initialised");
    initialised = true;
    return 0;
}

void *kmalloc(size_t size) {
    if(size == 0 || size > 2048)
        return NULL;
    for(int i = 0; i < KMALLOC_CACHE_COUNT; i++) {
        if(kmalloc_sizes[i] >= size) {
            return kmem_cache_alloc(kmalloc_caches[i]);
        }
    }
    return NULL;
}

void kfree(void *ptr) {
    if(ptr == NULL) return;
    page_t *page = slub_ptr_to_page(ptr);
    kmem_cache_free(slub_cache_by_id(slub_state_load(page).cache_id), ptr);
}

#ifdef SLUB_STRESS_TEST
    void kmalloc_audit(void) {
        for(uint32_t i = 0; i < KMALLOC_CACHE_COUNT; i++) {
            slub_audit(kmalloc_caches[i]);
        }
    }
#endif
