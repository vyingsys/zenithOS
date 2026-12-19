/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <zos/compile/limits.h>
#include <zos/fb.h>
#include <zos/mm/buddy.h>
#include <zos/mm/slub.h>
#include <zos/panic.h>
#include <zos/rng.h>
#include <zos/string.h>
#include <zos/sys/error.h>

typedef struct {
    void *obj;
    uint16_t size;
    uint8_t byte;
} slub_test_t;

#define SLOT_COUNT 4096
static slub_test_t slots[4096];

static void slot_check_and_free(uint16_t slot) {
    void *obj = slots[slot].obj;
    uint64_t size = slots[slot].size;
    for(uint32_t i = 0; i < size; i++) {
	uint8_t v = *(uint8_t *)(obj + i);
	if(v != slots[slot].byte)
	    panic("slub stress: corruption");
    }
    kfree(slots[slot].obj);
    slots[slot].obj = NULL;
}

void slub_stress_test(uint64_t seed) {
    printf("\n@i[SLUB STRESS]: Seed: %x", seed);
    srand(seed);
    uint32_t iterations = (rand() & 0xFFFFFF) + 0xFFFFFF;
    for(uint32_t i = 0; i < iterations; i++) {
        uint16_t slot = rand() % SLOT_COUNT;
        if(slots[slot].obj == NULL) {
            uint64_t max = 8ULL << (rand() % 9);
            uint64_t size = 1 + rand() % max;
            void *obj = kmalloc(size);
            if(obj == NULL)
            panic("slub stress: NULL");
            if((uintptr_t)obj % 16 != 0)
            panic("slub stress: misaligned pointer");
            uint8_t byte = rand() & 0xFF;
            memset(obj, byte, size);
            slots[slot].obj = obj;
            slots[slot].size = size;
            slots[slot].byte = byte;
        } else {
            slot_check_and_free(slot);
        }
    }
    for(uint16_t i = 0; i < SLOT_COUNT; i++) {
	    if(slots[i].obj != NULL) {
	        slot_check_and_free(i);
	    }
    }
    printf("\n@s[SLUB]: Stress test passed");
}

static void slot_alloc(struct kmem_cache* cache, uint16_t slot, uint16_t size, uint16_t align) {
    void *obj = kmem_cache_alloc(cache);
    if(obj == NULL) panic("slub stress: NULL");
    if((uintptr_t)obj % align != 0) panic("slub stress: misaligned pointer");
    uint8_t byte = rand() & 0xFF;
    memset(obj, byte, size);
    slots[slot].obj = obj;
    slots[slot].size = size;
    slots[slot].byte = byte;
}

static const uint16_t aligns[] = {0, 8, 16, 32, 64};
void slub_cache_stress_test(uint64_t seed) {
    printf("\n@i[SLUB STRESS]: Seed: %x", seed);
    srand(seed);
    uint32_t out_in = 1000;
    for(uint32_t i = 0; i < out_in; i++) {
        uint64_t before = buddy_available_pages();
        uint64_t size = 1 + rand() % 2048;
        uint16_t align = aligns[rand() % 5];
        uint16_t expected = align ? align : 8;
        uint64_t flags = (rand() & 1) ? SLAB_POISON : 0;
        struct kmem_cache* cache = kmem_cache_create("stress", size, align, flags);
        if(cache == NULL) panic("slub stress: create failed");
        uint32_t iterations = 0xFFF;
        for(uint32_t i = 0; i < iterations; i++) {
            uint16_t slot = rand() % SLOT_COUNT;
            if(slots[slot].obj == NULL) {
                slot_alloc(cache, slot, size, expected);
            } else {
                slot_check_and_free(slot);
            }
        }
        if(slots[0].obj == NULL) {
            slot_alloc(cache, 0, size, expected);
        }
        if(kmem_cache_destroy(cache)) panic("slub stress: destroyed alive cache");
        slot_check_and_free(0);
        slot_alloc(cache, 0, size, expected);
        for(uint16_t i = 0; i < SLOT_COUNT; i++) {
            if(slots[i].obj != NULL) {
                slot_check_and_free(i);
            }
        }
        if(!kmem_cache_destroy(cache)) panic("slub stress: could not destroy cache");
        uint64_t after = buddy_available_pages();
        if(before != after) {
            printf("\n@f[SLUB STRESS]: LEAK! %x vs %x", before, after);
            panic("slub stress: leak");
        }
    }
}

void slub_fail_double_free(void) {
    void* obj = kmalloc(8);
    kfree(obj);
    kfree(obj);
}

void slub_fail_canary(void) {
    uint8_t* obj = kmalloc(8);
    obj[8] = 0;
    kfree(obj);
}

void slub_fail_poison(void) {
    struct kmem_cache* cache = kmem_cache_create("fail_poison", 8, 8, SLAB_POISON);
    uint8_t* obj = kmem_cache_alloc(cache);
    kfree(obj);
    obj[0] = 0;
    obj = kmem_cache_alloc(cache);
    panic("slub stress: poison check failed"); 
}

void slub_fail_unaligned_free(void) {
    void* obj = kmalloc(8);
    kfree(obj + 8);
}

void slub_fail_freelist(void) {
    struct kmem_cache* cache = kmem_cache_create("fail_freelist", 8, 8, 0);
    uint8_t* obj = kmem_cache_alloc(cache);
    kfree(obj);
    obj[0] = 0xFA;
    obj[7] = 0xFA;
    obj = kmem_cache_alloc(cache);
    panic("slub stress: freelist check failed");
}
