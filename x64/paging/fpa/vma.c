// SPDX-License-Identifier: GPL-2.0-only
#include <zos/sys/rbtree.h>
#include <zos/compile/limits.h>
#include <zos/mm/slub.h>
#include <zos/string.h>
#include <zos/spinlock.h>
#include <zos/sys/error.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "vma.h"

static struct kmem_cache *vma_cache = NULL;
static struct kmem_cache *vma_tree_cache = NULL;

static int vma_cmp(const struct rb_node *a, const struct rb_node *b) {
    const struct vma *ia = container_of(a, struct vma, node);
    const struct vma *ib = container_of(b, struct vma, node);
    if(ia->start < ib->start) return -1;
    if(ia->start > ib->start) return 1;
    return 0;
}

struct vma *vma_find_containing(struct vma_tree *vt, uint64_t addr) {
    struct rb_node *curr = vt->tree.root;
    while(curr != NULL) {
        struct vma *node = container_of(curr, struct vma, node);
        if(addr < node->start) {
            curr = curr->left;
            continue;
        } else if(addr >= node->end) {
            curr = curr->right;
            continue;
        } else {
            return node;
        }
    }
    return NULL;
}

static struct rb_node *find_successor_by_key(struct rb_tree *tree, uint64_t key) {
    struct rb_node *curr = tree->root;
    struct rb_node *elected = NULL;
    while(curr != NULL) {
        struct vma *node = container_of(curr, struct vma, node);
        if(node->start >= key) {
            elected = curr;
            curr = curr->left;
            continue;
        } else {
            curr = curr->right;
        }
    }
    return elected;
}

struct vma *vma_check_overlap(struct vma_tree *vt, uint64_t start, uint64_t end) {
    struct rb_node *next = find_successor_by_key(&vt->tree, start);
    struct rb_node *prev = NULL;
    if(next != NULL) {
        prev = rb_prev(next);
    } else {
        prev = rb_rightmost(vt->tree.root);
    }
    struct vma *next_vma = (next != NULL) ? container_of(next, struct vma, node) : NULL;
    struct vma *prev_vma = (prev != NULL) ? container_of(prev, struct vma, node) : NULL;
    if(prev_vma != NULL && prev_vma->end > start) {
        return prev_vma;
    }
    if(next_vma != NULL && next_vma->start < end) {
        return next_vma;
    }
    return NULL;
}

int vma_insert(struct vma_tree *vt, struct vma *new_vma, struct vma **conflict) {
    if(new_vma->start >= new_vma->end) {
        if(conflict != NULL) *conflict = NULL;
        return -EINVAL;
    }
    if((new_vma->start % PAGE_SIZE != 0) || (new_vma->end % PAGE_SIZE != 0)) {
        if(conflict != NULL) *conflict = NULL;
        return -EINVAL;
    }
    if((vt->lower_bound > new_vma->start) || (vt->upper_bound < new_vma->end)) {
        if(conflict != NULL) *conflict = NULL;
        return -ERANGE;
    }
    struct vma *conflict_vma = vma_check_overlap(vt, new_vma->start, new_vma->end);
    if(conflict_vma != NULL) {
        if(conflict != NULL) *conflict = conflict_vma;
        return -EBUSY;
    }
    struct rb_node *conflict_node = rb_insert(&vt->tree, &new_vma->node);
    if(conflict_node != NULL) {
        if(conflict != NULL) *conflict = container_of(conflict_node, struct vma, node);
        return -EBUSY;
    }
    return 0;
}

static bool gap_fit(uint64_t gs, uint64_t ge, uint64_t size, uint64_t align, uint64_t phase, uint64_t guard, uint64_t *out) {
    if(ge <= gs) return false;
    uint64_t cand = gs + ((phase - gs) & (align - 1));
    if(cand < gs) return false;              /* overflow */
    if(cand > ge) return false;
    if(ge - cand < size + guard) return false;
    *out = cand;
    return true;
}

bool vma_find_gap(struct vma_tree *vt, uint64_t size, uint64_t align, uint64_t phase, uint64_t guard, uint64_t *out_addr) {
    if(align == 0 || (align & (align - 1)) != 0) return false;
    if(size == 0) return false;
    uint64_t prev_end = vt->lower_bound;
    struct rb_node *curr = rb_first(&vt->tree);
    while(curr != NULL) {
        struct vma *curr_vma = container_of(curr, struct vma, node);
        if(gap_fit(prev_end + guard, curr_vma->start, size, align, phase, guard, out_addr)) {
            return true;
        }
        prev_end = curr_vma->end;
        curr = rb_next(curr);
    }
    return gap_fit(prev_end + guard, vt->upper_bound, size, align, phase, guard, out_addr);
}

void vma_remove(struct vma_tree *vt, struct vma *victim) {
    rb_erase(&vt->tree, &victim->node);
    kmem_cache_free(vma_cache, victim);
}

void vma_erase_tree(struct vma_tree *vt) {
    while(vt->tree.root != NULL) {
        struct vma *v = container_of(vt->tree.root, struct vma, node);
        vma_remove(vt, v);
    }
    kmem_cache_free(vma_tree_cache, vt);
}

int vma_init(void) {
    vma_cache = kmem_cache_create("vma node cache", sizeof(struct vma), 8, SLAB_POISON);
    vma_tree_cache = kmem_cache_create("vma tree cache", sizeof(struct vma_tree), 8, SLAB_POISON);
    if(vma_cache == NULL || vma_tree_cache == NULL) {
        vma_cache = NULL;
        return -ENOMEM;
    }
    return 0;
}

struct vma_tree *vma_create_instance(uint64_t lower_bound, uint64_t upper_bound) {
    struct vma_tree *tree = kmem_cache_alloc(vma_tree_cache);
    if(tree == NULL) return NULL;
    memset(tree, 0, sizeof(struct vma_tree));
    rb_init(&tree->tree, vma_cmp);
    spin_init(&tree->lock);
    tree->upper_bound = upper_bound;
    tree->lower_bound = lower_bound;
    return tree;
}

struct vma *vma_create_node(uint64_t start, uint64_t end, int prot, int flags) {
    struct vma *v = kmem_cache_alloc(vma_cache);
    if(v == NULL) return NULL;
    memset(v, 0, sizeof(struct vma));
    v->start = start;
    v->end = end;
    v->prot = prot;
    v->flags = flags;
    return v;
}

void vma_free_node(struct vma* vma) {
    kmem_cache_free(vma_cache, vma);
}