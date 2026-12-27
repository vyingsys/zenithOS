/* SPDX-License-Identifier: GPL-2.0-only */
#include "stddef.h"
#include <zos/string.h>

int memcmp(const void *s1, const void *s2, size_t n)
{
    size_t ofs = 0;
    int c1 = 0;

    while(ofs < n && !(c1 = ((unsigned char *)s1)[ofs] - ((unsigned char *)s2)[ofs])) {
        ofs++;
    }
    return c1;
}

void *memmove(void *dst, const void *src, size_t len)
{
    size_t dir, pos;

    pos = len;
    dir = -1;

    if(dst < src) {
        pos = -1;
        dir = 1;
    }

    while(len) {
        pos += dir;
        ((char *)dst)[pos] = ((const char *)src)[pos];
        len--;
    }
    return dst;
}

void *memcpy(void *dst, const void *src, size_t len)
{
    size_t pos = 0;

    while(pos < len) {
        ((char *)dst)[pos] = ((const char *)src)[pos];
        pos++;
    }
    return dst;
}

void *memset(void *dst, int b, size_t len)
{
    unsigned char *p = dst;
    unsigned char v = (unsigned char)b;
    while(len--) {
        *(p++) = v;
    }
    return dst;
}

int strcmp(const char *a, const char *b)
{
    unsigned int c;
    int diff;

    while(!(diff = (unsigned char)*a++ - (c = (unsigned char)*b++)) && c);
    return diff;
}

size_t strlen(const char *str)
{
    size_t len;

    for(len = 0; str[len]; len++);
    return len;
}

size_t strnlen(const char *str, size_t maxlen)
{
    size_t len;

    for(len = 0; (len < maxlen) && str[len]; len++);
    return len;
}

char *strcpy(char *dst, const char *src)
{
    char *ret = dst;

    while((*dst++ = *src++));
    return ret;
}

char *strncpy(char *dst, const char *src, size_t size)
{
    size_t len;

    for(len = 0; len < size; len++)
        if((dst[len] = *src))
            src++;
    return dst;
}

char *strncat(char *dst, const char *src, size_t size)
{
    char *orig = dst;

    while(*dst)
        dst++;

    while(size && (*dst = *src)) {
        src++;
        dst++;
        size--;
    }

    *dst = 0;
    return orig;
}
