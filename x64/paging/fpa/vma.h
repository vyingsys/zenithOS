/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __MM_VIRT_FPA_VMA_H
#define __MM_VIRT_FPA_VMA_H

#include <zos/sys/rbtree.h>
#include <zos/spinlock_types.h>
#include <stdint.h>
#include <stdbool.h>

struct FILE;
struct vma {
    uint64_t start;
    uint64_t end;
    int prot;
    /* VMA flags are to be accessed with __atomic_*, except
     * for vma_create_node's initialization */
    int flags;
    struct FILE *backing_file;
    uint64_t file_offset;
    struct rb_node node;
};

#define VMA_RESERVING (1 << 0)
#define VMA_DYING (1 << 1)

struct vma_tree {
    struct rb_tree tree;
    uint64_t upper_bound;
    uint64_t lower_bound;
    spinlock_t lock;
};

/* Caller takes their lock - VMA is lockless by itself */
/* Pointers returned by vma_find_containing()/vma_check_overlap() are valid only
 * while the caller holds vt->lock: another core may vma_remove() them.
 * Exception: the caller that set VMA_RESERVING (via vma_create_node) or VMA_DYING
 * owns the node: it may keep using the pointer after dropping vt->lock, and
 * nobody else may remove it. Removal itself (vma_remove) still needs vt->lock. */
struct vma *vma_find_containing(struct vma_tree *vt, uint64_t addr);
struct vma *vma_check_overlap(struct vma_tree *vt, uint64_t start, uint64_t end);
int vma_insert(struct vma_tree *vt, struct vma *new_vma, struct vma **conflict);

/**
 * @param align -> power of 2
 * @param phase -> phys & (align - 1) -> result of virt % align
 * @param guard -> byte before and after the region
 * @param out_addr -> valid only if return value of func is true
 */
bool vma_find_gap(struct vma_tree *vt, uint64_t size, uint64_t align, uint64_t phase, uint64_t guard, uint64_t* out_addr);
void vma_remove(struct vma_tree *vt, struct vma *victim);
/* The tree must be unreachable: caller must NOT hold vt->lock (it is freed here). */
void vma_erase_tree(struct vma_tree *vt);
int vma_init(void);
struct vma_tree *vma_create_instance(uint64_t lower_bound, uint64_t upper_bound);
struct vma *vma_create_node(uint64_t start, uint64_t end, int prot, int flags);
void vma_free_node(struct vma* vma);

#endif