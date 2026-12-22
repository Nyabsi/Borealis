/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 *	YusufOzmen01 <yusufmarquina@gmail.com>
 */

#include "bq27xxx_update.h"
#include "bq27xxx.h"
#include "debug.h"
#include "device.h"
#include "fault.h"
#include "flash_regions.h"
#include "i2c.h"
#include "lds.h"
#include <delay.h>
#include <stdlib.h>
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"

#define GAUGE_ADDRESS 0x55
#define LOADER_ADDRESS 0x0B

bool bq27_update_refused(uint8_t type)
{
	if (type == BQ27520 && i2c_device("bq27520_rom") == 0xFF) {
		debug_log("LWU: no fuel gauge\n");
		return true;
	}

	uint8_t have = bq27_type();
	if (have == type || (type == BQ27520 && have == NO_GAUGE))
		return false;

	debug_log("LWU: invalid update (file target: %s)\n",
	          bq27_type_name(type));
	return true;
}

uint32_t bq27_apply_settings(void)
{
	static uint8_t set[BQ27_SET_MOST];
	struct region s;
	uint32_t got = 0, n;
	bool ok = false;

	debug_log("LWU: bq27421 fuel gauge...\n");
	int8_t h = device_open("flash_mcu");
	region_get(R_SCRATCHPAD, &s);
	/* less the 56-byte footer */
	n = s.used - 0x38;
	if (s.used <= 0x38 || n > sizeof set) {
		if (h != -1)
			device_close(h);
		return 1;
	}

	if (h == -1)
		return 1;

	device_read(h, s.offset, n, set, &got);
	if (got == n && !bq27_set_bad(set))
		ok = lds_write(LDS_GAUGE, LDS_GAUGE_LAST, 0, set, n);

	device_close(h);
	return !ok;
}

/* Update target 5, lines of TI's .bq.fs text, "W: AA RR DD ..." write, "C: ..." read and compare,
 * "R: AA RR n" read, "X: n" wait n ms, ";" a comment. AA is AA for the gauge, 16 for its loader. */
static struct {
	uint8_t loader;
	uint32_t length;
	char line[309];
	uint8_t got[0x20];
} fs;

static void two_numbers(const char *s, uint32_t *address, uint32_t *reg)
{
	FAIL_IF(!s);
	*address = (uint32_t)(strtol(s, 0, 16) >> 1);
	*reg = (uint32_t)strtol(s + 3, 0, 16);
}

static uint32_t bytes_of(const char *s, uint8_t *to)
{
	uint8_t *start = to;

	FAIL_IF(!s);

	for (; *s != '\n'; s += 3)
		*to++ = (uint8_t)strtol(s, 0, 16);
	return (uint32_t)(to - start);
}

static bool fs_line(const char *l) /* true to go on */
{
	uint8_t data[0x60], r;
	uint32_t address, reg, n;

	FAIL_IF(!l);
	switch (l[0]) {
	case ';':
		return true;
	case 'W':
		two_numbers(l + 3, &address, &reg);
		n = bytes_of(l + 8, data);

		if (address == GAUGE_ADDRESS)
			r = bq27_write((uint8_t)reg, data, n);
		else if (address == LOADER_ADDRESS)
			r = i2c_dev_write(fs.loader, (uint8_t)reg, data, n);
		else
			ASSERT_FAILED();
		if (r)
			debug_log(
				"LWU: write to device 0x%02x error, ignoring\n",
				(unsigned)address);
		return true;
	case 'R':
		two_numbers(l + 3, &address, &reg);
		n = (uint32_t)strtol(l + 8, 0, 10);
		memset(fs.got, 0xFF, sizeof fs.got);

		if (address == GAUGE_ADDRESS)
			r = bq27_read((uint8_t)reg, fs.got, n);
		else if (address == LOADER_ADDRESS)
			r = i2c_dev_read(fs.loader, (uint8_t)reg, fs.got, n);
		else
			ASSERT_FAILED();
		if (r) {
			debug_log("LWU: read error\n");
			return false;
		}

		return true;
	case 'C':
		two_numbers(l + 3, &address, &reg);
		n = bytes_of(l + 8, data);
		memset(fs.got, 0xFF, sizeof fs.got);

		if (address == GAUGE_ADDRESS)
			r = bq27_read((uint8_t)reg, fs.got, n);
		else if (address == LOADER_ADDRESS)
			r = i2c_dev_read(fs.loader, (uint8_t)reg, fs.got, n);
		else
			ASSERT_FAILED();
		if (r) {
			debug_log("LWU: read error\n");
			return false;
		}

		for (uint32_t i = 0; i < n; i++)
			if (fs.got[i] != data[i]) {
				debug_log("LWU: fuel gauge %02x != %02x\n",
				          fs.got[i], data[i]);
				return false;
			}
		return true;
	case 'X':
		vTaskDelay((uint32_t)strtol(l + 3, 0, 10));
		return true;
	}

	debug_log("LWU: bad fuel gauge .bq.fs file\n");
	return false;
}

bool bq27_fs_text(const uint8_t *text, uint32_t n) /* true if it failed */
{
	for (uint32_t i = 0; i < n; i++) {
		char ch = (char)text[i];
		bool hex = (ch >= '0' && ch <= '9') ||
		           (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F');
		if (!hex && ch != '\n' && ch != ' ' && ch != ':' && ch != ';' &&
		    ch != 'R' && ch != 'W' && ch != 'X')
			continue;
		if (fs.length >= sizeof fs.line)
			fs.length = sizeof fs.line - 1;

		fs.line[fs.length++] = ch;
		if (ch != '\n')
			continue;
		if (!fs_line(fs.line))
			return true;

		fs.length = 0;
	}

	return false;
}

bool bq27_fs_begin(void) /* true if there is no BQ27520 to update */
{
	debug_log("LWU: bq27520 fuel gauge...\n");
	fs.loader = i2c_device("bq27520_rom");
	if (bq27_type() == BQ27520 && fs.loader != 0xFF)
		return false;

	debug_log("LWU: bq27520 fuel gauge error\n");
	return true;
}

void bq27_fs_end(void)
{
	bq27_tell(BQ27_RESET);
}
