/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Minimal freestanding C library functions and UART debug logger.
 * Compiled with -fno-builtin -fno-tree-loop-distribute-patterns so GCC
 * never rewrites loops into recursive calls to memcpy/memset.
 */

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "board.h"
#include "dbg.h"

__attribute__((used)) void *memcpy(void *dst, const void *src, size_t n)
{
	uint8_t *d = (uint8_t *)dst;
	const uint8_t *s = (const uint8_t *)src;

	if ((((uintptr_t)d | (uintptr_t)s) & 3U) == 0U) {
		while (n >= 4U) {
			*(uint32_t *)d = *(const uint32_t *)s;
			d += 4;
			s += 4;
			n -= 4;
		}
	}
	while (n--) {
		*d++ = *s++;
	}
	return dst;
}

__attribute__((used)) void *memmove(void *dst, const void *src, size_t n)
{
	uint8_t *d = (uint8_t *)dst;
	const uint8_t *s = (const uint8_t *)src;

	if (d < s) {
		return memcpy(dst, src, n);
	}
	if (d > s) {
		while (n--) {
			d[n] = s[n];
		}
	}
	return dst;
}

__attribute__((used)) void *memset(void *dst, int c, size_t n)
{
	uint8_t *d = (uint8_t *)dst;
	uint8_t v = (uint8_t)c;

	if (((uintptr_t)d & 3U) == 0U && n >= 4U) {
		uint32_t v32 = (uint32_t)v * 0x01010101U;
		while (n >= 4U) {
			*(uint32_t *)d = v32;
			d += 4;
			n -= 4;
		}
	}
	while (n--) {
		*d++ = v;
	}
	return dst;
}

__attribute__((used)) int memcmp(const void *s1, const void *s2, size_t n)
{
	const uint8_t *a = (const uint8_t *)s1;
	const uint8_t *b = (const uint8_t *)s2;

	while (n--) {
		if (*a != *b) {
			return (int)*a - (int)*b;
		}
		a++;
		b++;
	}
	return 0;
}

__attribute__((used)) size_t strlen(const char *s)
{
	size_t len = 0;

	while (s[len] != '\0') {
		len++;
	}
	return len;
}

#if DEBUG_UART

static void dbg_putc(char ch)
{
	if (ch == '\n') {
		board_uart_putc('\r');
	}
	board_uart_putc(ch);
}

static void dbg_print_uint(uint32_t val, uint32_t base, int width, char pad, int upper)
{
	char buf[12];
	int i = 0;
	const char *digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";

	if (val == 0U) {
		buf[i++] = '0';
	} else {
		while (val != 0U) {
			buf[i++] = digits[val % base];
			val /= base;
		}
	}
	while (i < width && i < (int)sizeof(buf)) {
		buf[i++] = pad;
	}
	while (i > 0) {
		dbg_putc(buf[--i]);
	}
}

void dbg_puts(const char *s)
{
	while (*s != '\0') {
		dbg_putc(*s++);
	}
}

void dbg_printf(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	while (*fmt != '\0') {
		if (*fmt != '%') {
			dbg_putc(*fmt++);
			continue;
		}
		fmt++;
		char pad = ' ';
		int width = 0;
		if (*fmt == '0') {
			pad = '0';
			fmt++;
		}
		while (*fmt >= '0' && *fmt <= '9') {
			width = width * 10 + (*fmt - '0');
			fmt++;
		}
		if (*fmt == 'l') {
			fmt++;
		}
		switch (*fmt) {
		case 'c':
			dbg_putc((char)va_arg(ap, int));
			break;
		case 's': {
			const char *s = va_arg(ap, const char *);
			dbg_puts(s ? s : "(null)");
			break;
		}
		case 'd': {
			int32_t v = va_arg(ap, int32_t);
			uint32_t uv;
			if (v < 0) {
				dbg_putc('-');
				uv = (uint32_t)(-(v + 1)) + 1U;
			} else {
				uv = (uint32_t)v;
			}
			dbg_print_uint(uv, 10U, width, pad, 0);
			break;
		}
		case 'u':
			dbg_print_uint(va_arg(ap, uint32_t), 10U, width, pad, 0);
			break;
		case 'x':
			dbg_print_uint(va_arg(ap, uint32_t), 16U, width, pad, 0);
			break;
		case 'X':
			dbg_print_uint(va_arg(ap, uint32_t), 16U, width, pad, 1);
			break;
		case '%':
			dbg_putc('%');
			break;
		case '\0':
			goto done;
		default:
			dbg_putc('%');
			dbg_putc(*fmt);
			break;
		}
		fmt++;
	}
done:
	va_end(ap);
}

#endif /* DEBUG_UART */
