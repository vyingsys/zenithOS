/* SPDX-License-Identifier: GPL-2.0-only */
#include "kmem_internal.h"
#include <zos/mm/buddy.h>
#include <zos/mm/page.h>    
#include <zos/string.h>
#include <zos/virt.h>

#define SLUB_BUDDY_ORDER 0x0

void slub_slab_destroy(kmem_cache_t *cache, page_t *page) {
    if(slub_state_load(page).inuse != 0) panic("slub: called destroy on used slab");
    void *page_virt = PFN2V(page_to_pfn(page));
    for(uint32_t i = 0; i < cache->objs_per_slab; i++) {
        void *obj = page_virt + (i * cache->obj_stride);
        slub_check_free_obj(cache, obj);
    }
    ClearPageSlab(page);
    slub_state_t zero;
    zero.raw = 0;
    slub_state_store(page, zero);
    buddy_free(page_virt, SLUB_BUDDY_ORDER);
}

page_t *slub_slab_create(kmem_cache_t *cache) {
    if(cache == NULL) return NULL;
    void *virt = buddy_alloc(SLUB_BUDDY_ORDER, ZONE_NORMAL);
    if(virt == NULL) return NULL;
    page_t *page = pfn_to_page(V2PFN(virt));
    page->slub.next = page->slub.prev = NULL;
    for(uint64_t i = 0; i < cache->objs_per_slab; i++) {
        void *obj = virt + (i * cache->obj_stride);
        *(uint64_t *)(obj + cache->canary_offset) = SLUB_CANARY_FREE;
        if(i + 1 == cache->objs_per_slab) {
            *(void **)(obj + cache->freeptr_offset) = SLUB_FREELIST_END;
        } else {
            *(void **)(obj + cache->freeptr_offset) = virt + (i + 1) * cache->obj_stride;
        }
        if(cache->flags & SLAB_POISON) {
            memset(obj, SLUB_POISON_BYTE, cache->obj_size);
        }
    }
    slub_state_t st;
    st.raw = 0;
    st.cache_id = slub_cache_id(cache);
    slub_state_store(page, st);
    SetPageSlab(page);
    return page;
}