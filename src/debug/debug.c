/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "debug.h"
#include "debug_text.h"
#include "stopwatch.h"
#include "uart.h"
#include "shell.h"

void debug_putc(char c)
{
	if (c == '\n')
		debug_putc('\r');
	if ((ITM->TCR & 1) && (ITM->TER & 1)) { /* a debugger is listening */
		while (!ITM->PORT[0].u32) {
		}

		ITM->PORT[0].u8 = (uint8_t)c;
	}

	debug_text_put(c);
	uart_put(c);
}

void debug_flush(uint32_t arg)
{
	(void)arg;
	if (!debug_text_empty(0))
		shell_wake(2);
}

void debug_time(void)
{
	uint32_t t = time_ms();

	debug_printf("%d:%02d:%02d.%03d ", (int)(t / 3600000),
	             (int)(t / 60000 % 60), (int)(t / 1000 % 60),
	             (int)(t % 1000));
}
