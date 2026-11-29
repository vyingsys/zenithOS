/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _STRING_H
#define _STRING_H

#include "stddef.h"

int memcmp(const void *s1, const void *s2, size_t n);
void *memcpy(void *dst, const void *src, size_t len);
void *memmove(void *dst, const void *src, size_t len);
void *memset(void *dst, int b, size_t len);
int strcmp(const char *a, const char *b);
size_t strlen(const char *str);
size_t strnlen(const char *str, size_t maxlen);
char *strcpy(char *dst, const char *src);
char *strncpy(char *dst, const char *src, size_t size);
char *strncat(char *dst, const char *src, size_t size);

#endif /* _STRING_H */