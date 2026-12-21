/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "debug_printf.h"
#include "debug.h"
#include <stdarg.h>
#include <string.h>

static void number(uint32_t v, unsigned base, int width, char pad,
                   bool negative)
{
	char t[12];
	int n = 0;

	do {
		t[n++] = "0123456789abcdef"[v % base];
		v /= base;
	} while (v);
	if (negative)
		t[n++] = '-';
	while (width-- > n)
		debug_putc(pad);
	while (n)
		debug_putc(t[--n]);
}

static void decimal(float v, int width, char pad, int places)
{
	bool negative = v < 0;
	if (negative)
		v = -v;

	uint32_t whole = (uint32_t)v, w = whole;
	int n = 0;

	if (places > 16)
		places = 16;

	v -= (float)whole;
	do {
		v *= 10.0f;
		n++;
	} while (places < 0 ? n < 6 && v != (float)(uint32_t)v : n < places);
	int length = negative + n + 1;

	do {
		w /= 10;
		length++;
	} while (w && length < width);
	if (negative && pad == '0')
		debug_putc('-');
	while (length++ < width)
		debug_putc(pad);
	if (negative && pad != '0')
		debug_putc('-');

	number(whole, 10, 0, ' ', false);
	debug_putc('.');
	number((uint32_t)v, 10, n, '0', false);
}

void debug_printf(const char *s, ...)
{
	va_list a;

	va_start(a, s);

	for (; *s; s++) {
		char pad = ' ';
		bool left = false;
		int width = 0, places = -1;

		if (*s != '%') {
			debug_putc(*s);
			continue;
		}

		s++;
		if (*s == '0') {
			pad = '0';
			s++;
		}

		if (*s == '-') {
			left = true;
			s++;
		}

		while (*s >= '0' && *s <= '9')
			width = width * 10 + *s++ - '0';
		if (*s == '.') {
			places = s[1] - '0';
			s += 2;
		}

		switch (*s) {
		case 'c':
			debug_putc((char)va_arg(a, int));
			break;
		case 's': {
			const char *t = va_arg(a, const char *);
			int space = width - (int)strlen(t);

			if (!left)
				for (; space > 0; space--)
					debug_putc(' ');
			while (*t)
				debug_putc(*t++);
			for (; space > 0; space--)
				debug_putc(' ');
			break;
		}
		case 'd':
		case 'i': {
			int v = va_arg(a, int);

			number(v < 0 ? -(uint32_t)v : (uint32_t)v, 10, width,
			       pad, v < 0);
			break;
		}
		case 'u':
			number(va_arg(a, unsigned), 10, width, pad, false);
			break;
		case 'x':
		case 'X':
		case 'p':
			number(va_arg(a, unsigned), 16, width, pad, false);
			break;
		case 'f':
			decimal((float)va_arg(a, double), width, pad, places);
			break;
		case '%':
			debug_putc('%');
			break;
		case 0:
			s--;
			break;
		default:
			debug_putc('%');
			debug_putc(*s);
		}
	}

	va_end(a);
}
