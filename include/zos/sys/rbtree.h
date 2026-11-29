/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef RED_BLACK_TREE_BUILD_H
#define RED_BLACK_TREE_BUILD_H

#include <stdint.h>
#include <stddef.h>

#define container_of(ptr, type, member) \
((type *)((char *)(ptr) - offsetof(type, member)))

typedef enum { RB_RED, RB_BLACK } rb_color_t;

struct rb_node {
    struct rb_node *parent;
    struct rb_node *left;
    struct rb_node *right;
    rb_color_t color;
};

struct rb_tree {
    struct rb_node *root;
    int (*cmp)(const struct rb_node *a, const struct rb_node *b);
};

struct rb_node *rb_insert(struct rb_tree *tree, struct rb_node *node);
struct rb_node *rb_find(struct rb_tree *tree, const struct rb_node *key);
struct rb_node *rb_first(struct rb_tree *tree);
struct rb_node *rb_next(struct rb_node *node);
struct rb_node *rb_prev(struct rb_node *node);
struct rb_node *rb_erase(struct rb_tree *tree, struct rb_node *z);
struct rb_node *rb_leftmost(struct rb_node *n);
struct rb_node *rb_rightmost(struct rb_node *n);
void rb_init(struct rb_tree *tree, int (*cmp)(const struct rb_node *, const struct rb_node *));

#endif