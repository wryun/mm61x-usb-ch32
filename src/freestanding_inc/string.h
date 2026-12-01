/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Minimal freestanding <string.h> declarations backed by src/mini_libc.c.
 */

#ifndef FREESTANDING_STRING_H_
#define FREESTANDING_STRING_H_

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

void *memcpy(void *dst, const void *src, size_t n);
void *memmove(void *dst, const void *src, size_t n);
void *memset(void *dst, int c, size_t n);
int memcmp(const void *s1, const void *s2, size_t n);
size_t strlen(const char *s);

#ifdef __cplusplus
}
#endif

#endif /* FREESTANDING_STRING_H_ */
