/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef DEBUG_H
#define DEBUG_H

#include "common.h"
#include "debug_printf.h"

void debug_time(void);
void debug_putc(char c);
void debug_flush(uint32_t arg);

#define debug_log(...)                     \
	do {                               \
		debug_time();              \
		debug_printf(__VA_ARGS__); \
	} while (0)

#endif
