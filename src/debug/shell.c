/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "shell.h"
#include "shell_task.h"
#include "uart.h"
#include "debug.h"
#include "hid_debug.h"
#include "debug_text.h"
#include "rtos.h"
#include "shell_commands.h"
#include "ticks.h"
#include "usb_manager.h"
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "event_groups.h"

static char line[128], last[128];
static uint32_t len;

static void run(void)
{
	char *argv[16];
	int argc = 0;
	bool in = false;

	for (char *p = line; *p; p++) {
		bool space = *p == ' ' || (*p >= '\t' && *p <= '\r');
		if (space) {
			if (in)
				*p = 0;

			in = false;
		} else if (!in && argc < 16) {
			argv[argc++] = p;
			in = true;
		}
	}

	if (!argc)
		return;

	shell_command(argc, argv);
}

static void prompt(void)
{
	debug_printf("%s", "# ");
}

static void key(char c)
{
	switch (c) {
	case 0:
		return;
	case '\r':
	case '\n':
		debug_putc('\n');
		if (len) {
			strcpy(last, line);
			run();
			len = 0;
			memset(line, 0, sizeof line);
		}

		prompt();
		return;
	case '\b':
	case 0x7F:
		if (!len)
			return;

		line[--len] = 0;
		debug_putc(c);
		debug_putc(' ');
		debug_putc(c);
		return;
	case 'A': /* up arrow gives the last line again */
		if (len < 2 || line[len - 2] != 0x1B || line[len - 1] != '[')
			break;

		debug_printf("A\n\r");
		memset(line, ' ', strlen(line));
		debug_printf("%s\r", line);
		strcpy(line, last);
		len = strlen(line);
		prompt();
		debug_printf("%s", line);
		return;
	}

	if (len >= sizeof line - 1)
		return;

	debug_putc(c);
	line[len++] = c;
}

static bool started;
/* 1 keys have come, 2 text is waiting for the PC */
static EventGroupHandle_t wake;

void shell_wake(uint32_t bits)
{
	if (!started)
		return;
	if (__get_IPSR()) {
		BaseType_t woken = pdFALSE;
		if (xEventGroupSetBitsFromISR(wake, bits, &woken) == pdPASS &&
		    woken)
			portYIELD_FROM_ISR(woken);
		return;
	}

	xEventGroupSetBits(wake, bits);
}

static void woken(uint32_t bits)
{
	uint8_t c, text[62];

	if (bits & 1) {
		if (uart_key(&c))
			key((char)c);
		if (usb_host() && debug_usb_key(&c))
			key((char)c);
	}

	if ((bits & 2) && usb_host()) {
		uint32_t n = debug_text_read(0, text, sizeof text);

		debug_usb_write(text, n);

		if (debug_text_waiting(0))
			shell_wake(2);
	}
}

bool shell_type(const uint8_t *text, uint32_t n)
{
	if (!started || __get_IPSR())
		return false;
	for (uint32_t i = 0; i < n; i++)
		key((char)text[i]);
	return true;
}

void shell_begin(void)
{
	started = true;
	prompt();
}

void shell_step(void)
{
	woken(xEventGroupWaitBits(wake, 3, pdTRUE, pdFALSE, portMAX_DELAY));
}

void shell_start(void)
{
	static StaticEventGroup_t group;
	static TaskHandle_t task;
	if (task)
		return;

	task = shell_task_start();
	wake = xEventGroupCreateStatic(&group);
	tick_after(debug_flush, 1, false, 0);
}
