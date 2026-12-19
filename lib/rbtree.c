/* SPDX-License-Identifier: GPL-2.0-only */
#include <zos/sys/rbtree.h>
#include <stddef.h>
#include <stdint.h>

static void rotate_left(struct rb_tree *tree, struct rb_node *x) {
    struct rb_node *y = x->right;
    struct rb_node *b = y->left;
    x->right = b;
    if(b != NULL) {
        b->parent = x;
    }
    if(tree->root == x) {
        tree->root = y;
    } else if(x->parent->left == x) {
        x->parent->left = y;
    } else {
        x->parent->right = y;
    }
    y->parent = x->parent;
    x->parent = y;
    y->left = x;
}

static void rotate_right(struct rb_tree *tree, struct rb_node *x) {
    struct rb_node *y = x->left;
    struct rb_node *b = y->right;
    x->left = b;
    if(b != NULL) {
        b->parent = x;
    }
    if(tree->root == x) {
        tree->root = y;
    } else if(x->parent->left == x) {
        x->parent->left = y;
    } else {
        x->parent->right = y;
    }
    y->parent = x->parent;
    x->parent = y;
    y->right = x;
}

static rb_color_t node_color(struct rb_node *n) {
    return n == NULL ? RB_BLACK : n->color;
}

static void rb_fixup(struct rb_tree *tree, struct rb_node *node) {
    while(node != tree->root && node->parent->color == RB_RED) {
        struct rb_node *parent = node->parent;
        struct rb_node *grandparent = parent->parent;
        if(parent == grandparent->left) {
            struct rb_node *uncle = grandparent->right;
            if(node_color(uncle) == RB_RED) {
                parent->color = RB_BLACK;
                uncle->color = RB_BLACK;
                grandparent->color = RB_RED;
                node = grandparent;
                continue;
            } else if(node == parent->right) {
                rotate_left(tree, parent);
                node = parent;

                parent->parent->color = RB_BLACK;
                grandparent->color = RB_RED;
                rotate_right(tree, grandparent);
                continue;
            } else if(node == parent->left) {
                parent->color = RB_BLACK;
                grandparent->color = RB_RED;
                rotate_right(tree, grandparent);
                continue;
            }
        } else {
            struct rb_node *uncle = grandparent->left;
            if(node_color(uncle) == RB_RED) {
                parent->color = RB_BLACK;
                uncle->color = RB_BLACK;
                grandparent->color = RB_RED;
                node = grandparent;
                continue;
            } else if(node == parent->left) {
                rotate_right(tree, parent);
                node = parent;

                parent->parent->color = RB_BLACK;
                grandparent->color = RB_RED;
                rotate_left(tree, grandparent);
                continue;
            } else if(node == parent->right) {
                parent->color = RB_BLACK;
                grandparent->color = RB_RED;
                rotate_left(tree, grandparent);
                continue;
            }
        }
    }
    tree->root->color = RB_BLACK;
}

struct rb_node *rb_insert(struct rb_tree *tree, struct rb_node *node) {
    node->left = NULL;
    node->right = NULL;
    node->parent = NULL;
    node->color = RB_RED;
    if(tree->root == NULL) {
        tree->root = node;
        node->color = RB_BLACK;
        return NULL;
    }

    struct rb_node *parent = NULL;
    struct rb_node *curr = tree->root;
    int last_cmp = 0;
    while(curr != NULL) {
        parent = curr;
        last_cmp = tree->cmp(curr, node);
        if(last_cmp == 0) {
            return curr;
        } else if(last_cmp > 0) {
            curr = curr->left;
        } else {
            curr = curr->right;
        }
    }
    if(last_cmp > 0) {
        parent->left = node;
    } else {
        parent->right = node;
    }
    node->parent = parent;
    rb_fixup(tree, node);
    return NULL;
}

struct rb_node *rb_find(struct rb_tree *tree, const struct rb_node *key) {
    struct rb_node *curr = tree->root;
    int last_cmp = 0;
    while(curr != NULL) {
        last_cmp = tree->cmp(curr, key);
        if(last_cmp == 0) {
            return curr;
        } else if(last_cmp > 0) {
            curr = curr->left;
        } else {
            curr = curr->right;
        }
    }
    return NULL;
}

struct rb_node *rb_leftmost(struct rb_node *n) {
    struct rb_node *curr = n;
    while(curr != NULL) {
        if(curr->left == NULL) {
            return curr;
        }
        curr = curr->left;
    }
    return NULL;
}

struct rb_node *rb_rightmost(struct rb_node *n) {
    struct rb_node *curr = n;
    while(curr != NULL) {
        if(curr->right == NULL) {
            return curr;
        }
        curr = curr->right;
    }
    return NULL;
}

struct rb_node *rb_first(struct rb_tree *tree) {
    return rb_leftmost(tree->root);
}

struct rb_node *rb_next(struct rb_node *node) {
    if(node->right != NULL) {
        return rb_leftmost(node->right);
    } else {
        struct rb_node *curr = node;
        struct rb_node *parent = node->parent;
        while(parent != NULL && curr == parent->right) {
            curr = parent;
            parent = parent->parent;
        }
        return parent;
    }
}

struct rb_node *rb_prev(struct rb_node *node) {
    if(node->left != NULL) {
        return rb_rightmost(node->left);
    } else {
        struct rb_node *curr = node;
        struct rb_node *parent = node->parent;
        while(parent != NULL && curr == parent->left) {
            curr = parent;
            parent = parent->parent;
        }
        return parent;
    }
}

static void transplant(struct rb_tree *tree, struct rb_node *u, struct rb_node *v) {
    if(u == tree->root) {
        tree->root = v;
    } else {
        if(u == u->parent->left) {
            u->parent->left = v;
        } else {
            u->parent->right = v;
        }
    }
    if(v != NULL) {
        v->parent = u->parent;
    }
}

static void rb_erase_fixup(struct rb_tree *tree, struct rb_node *x, struct rb_node *x_parent) {
    while(x != tree->root && node_color(x) == RB_BLACK) {
        if(x == x_parent->left) {
            struct rb_node* w = x_parent->right;
            if(node_color(w) == RB_RED) {
                w->color = RB_BLACK;
                w->parent->color = RB_RED;
                rotate_left(tree, x_parent);
                w = x_parent->right;
            }
            if(node_color(w->left) == RB_BLACK && node_color(w->right) == RB_BLACK) {
                w->color = RB_RED;
                x = x_parent;
                x_parent = x_parent->parent;
                continue;
            }
            if(node_color(w->left) == RB_RED && node_color(w->right) == RB_BLACK) {
                w->left->color = RB_BLACK;
                w->color = RB_RED;
                rotate_right(tree, w);
                w = x_parent->right;
            }
            if(node_color(w->right) == RB_RED) {
                w->color = x_parent->color;
                x_parent->color = RB_BLACK;
                w->right->color = RB_BLACK;
                rotate_left(tree, x_parent);
                x = tree->root;
            }
        } else {
            struct rb_node* w = x_parent->left;
            if(node_color(w) == RB_RED) {
                w->color = RB_BLACK;
                w->parent->color = RB_RED;
                rotate_right(tree, x_parent);
                w = x_parent->left;
            }
            if(node_color(w->right) == RB_BLACK && node_color(w->left) == RB_BLACK) {
                w->color = RB_RED;
                x = x_parent;
                x_parent = x_parent->parent;
                continue;
            }
            if(node_color(w->right) == RB_RED && node_color(w->left) == RB_BLACK) {
                w->right->color = RB_BLACK;
                w->color = RB_RED;
                rotate_left(tree, w);
                w = x_parent->left;
            }
            if(node_color(w->left) == RB_RED) {
                w->color = x_parent->color;
                x_parent->color = RB_BLACK;
                w->left->color = RB_BLACK;
                rotate_right(tree, x_parent);
                x = tree->root;
            }
        }
    }
    if(node_color(x) == RB_RED) {
        x->color = RB_BLACK;
    }
}

struct rb_node *rb_erase(struct rb_tree *tree, struct rb_node *z) {
    struct rb_node *x_parent = z->parent;
    struct rb_node *x = NULL;
    rb_color_t original_color = 0;
    if(z->left == NULL) {
        x = z->right;
        original_color = z->color;
        transplant(tree, z, z->right);
    } else if(z->right == NULL) {
        x = z->left;
        original_color = z->color;
        transplant(tree, z, z->left);
    } else {
        struct rb_node* y = rb_leftmost(z->right);
        original_color = y->color;
        if(y == z->right) {
            transplant(tree, z, y);
            x = y->right;
            x_parent = y;
        } else {
            x = y->right;
            x_parent = y->parent;
            transplant(tree, y, y->right);
            transplant(tree, z, y);
            y->right = z->right;
            y->right->parent = y;
        }
        y->left = z->left;
        y->left->parent = y;
        y->color = z->color;
    }
    if(original_color == RB_BLACK) {
        rb_erase_fixup(tree, x, x_parent);
    }
    return z;
}

void rb_init(struct rb_tree *tree, int (*cmp)(const struct rb_node *, const struct rb_node *)) {
    tree->root = NULL;
    tree->cmp = cmp;
}
