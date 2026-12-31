#ifndef LIST_HEAD_H
#define LIST_HEAD_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "common.h"
#include "bug.h"

#define list_entry(ptr, type, member) container_of(ptr, type, member)

struct list_head {
    struct list_head *next, *prev;
};

#define INIT_LIST_HEAD(ptr) do { (ptr)->next = (ptr)->prev = (ptr); } while(0)
#define LIST_HEAD_INIT(name) { .next = &(name), .prev = &(name) }
static inline bool list_empty(const struct list_head* head) {
    return (head->next == head);
}

static inline void __list_add(struct list_head* new, struct list_head* prev, struct list_head* next) {
    new->prev = prev;
    new->next = next;
    prev->next = new;
    next->prev = new;
}

static inline void list_add(struct list_head* new, struct list_head* head) {
    __list_add(new, head, head->next);
}

static inline void list_add_tail(struct list_head* new, struct list_head* head) {
    __list_add(new, head->prev, head);
}

static inline void list_del(struct list_head* entry) {
    entry->prev->next = entry->next;
    entry->next->prev = entry->prev;
    entry->prev = entry->next = NULL;
}

static inline void list_check(const struct list_head* head) {
    const struct list_head* n = head;
    do {
        BUG_ON(n->next->prev != n);
        BUG_ON(n->prev->next != n);
        n = n->next;
    } while(n != head);
}

#define list_for_each_entry(pos, head, member) \
    for(pos = list_entry((head)->next, typeof(*(pos)), member); \
        &(pos)->member != (head); \
        pos = list_entry((pos)->member.next, typeof(*(pos)), member))

#define list_for_each_entry_safe(pos, n, head, member) \
    for(pos = list_entry((head)->next, typeof(*(pos)), member), n = list_entry((pos)->member.next, typeof(*(pos)), member); \
        &(pos)->member != (head); \
        pos = n, n = list_entry((n)->member.next, typeof(*(n)), member))

#define list_prepare_entry(pos, head, member) (((pos) != NULL) ? (pos) : list_entry((head), typeof(*(pos)), member))

#define list_for_each_entry_continue(pos, head, member) \
    for((pos) = list_entry((pos)->member.next, typeof(*(pos)), member); \
        &(pos)->member != (head); \
        pos = list_entry((pos)->member.next, typeof(*(pos)), member))

#endif
