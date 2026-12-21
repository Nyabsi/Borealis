/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "lds.h"
#include "debug.h"
#include "device.h"
#include "fault.h"
#include "flash.h"
#include "flash_regions.h"
#include <string.h>

#define STORE 0x0047A000u
#define BLOCK 0x84 /* mark 0xA5, 0, checksum (2 bytes), 128 bytes */
#define BLOCKS 0x3E

static uint16_t checksum(const uint8_t *p, uint32_t n)
{
	uint16_t c = 0xFFFF;

	while (n--) {
		c = (uint16_t)(c >> 8 | c << 8) ^ *p++;
		c ^= (c & 0xFF) >> 4;
		c ^= (uint16_t)(c << 12);
		c ^= (uint16_t)((c & 0xFF) << 5);
	}

	return c;
}

static int8_t flash = -1;
#define AT(b) (STORE - IFLASH_ADDR + (uint32_t)(b) * BLOCK)

static bool block_read(uint8_t b, uint8_t out[BLOCK])
{
	uint32_t got = 0;
	if (device_read(flash, AT(b), BLOCK, out, &got) || got != BLOCK)
		return false;
	return out[0] == 0xA5 &&
	       (out[2] | out[3] << 8) == checksum(out + 4, 128);
}

static void start(void)
{
	static bool started;
	uint8_t first[BLOCK] = { 0 };
	struct region r;

	if (started)
		return;

	started = true;
	flash = device_open("flash_mcu");
	block_read(0, first);
	region_get(R_DATA_STORE, &r);
	if (r.used || first[0] != 0xA5)
		return;

	debug_log("LDS: erasing all blocks\n");
	device_erase(flash, r.offset, r.size, 0);
}

static bool fits(uint8_t first, uint8_t last, uint32_t at, uint32_t n)
{
	return first <= last && last < BLOCKS &&
	       (uint32_t)(last - first) * 128 + 128 >= n + at;
}

bool lds_read(uint8_t first, uint8_t last, uint32_t at, void *to, uint32_t n)
{
	uint8_t block[BLOCK], *out = to;

	FAIL_IF(!to);
	start();

	if (!fits(first, last, at, n))
		return false;

	uint8_t b = (uint8_t)(first + (at >> 7));
	for (at &= 0x7F; n; b++, at = 0) {
		if (!block_read(b, block))
			return false;

		uint32_t part = 128 - at < n ? 128 - at : n;
		memcpy(out, block + 4 + at, part);
		out += part;
		n -= part;
	}

	return true;
}

bool lds_write(uint8_t first, uint8_t last, uint32_t at, const void *from,
               uint32_t n)
{
	uint8_t block[BLOCK];
	const uint8_t *in = from;

	FAIL_IF(!from);
	start();

	if (!fits(first, last, at, n))
		return false;

	uint8_t b = (uint8_t)(first + (at >> 7));
	for (at &= 0x7F; n; b++, at = 0) {
		if (!block_read(b, block))
			memset(block, 0, sizeof block);

		uint32_t part = 128 - at < n ? 128 - at : n;
		memcpy(block + 4 + at, in, part);
		block[0] = 0xA5;
		block[1] = 0;
		uint16_t c = checksum(block + 4, 128);
		block[2] = (uint8_t)c;
		block[3] = (uint8_t)(c >> 8);
		uint32_t done = 0;
		if (device_write(flash, AT(b), BLOCK, block, &done))
			return false;

		/* the flash map says the whole store is in use */
		struct region r;
		region_get(R_DATA_STORE, &r);
		r.used = BLOCKS * BLOCK;
		region_set(R_DATA_STORE, &r);
		in += part;
		n -= part;
	}

	return true;
}

/* leaves the blocks without their mark, so that they read as never written */
void lds_erase(uint8_t first, uint8_t last)
{
	static const uint8_t blank[BLOCK];

	start();

	if (first > last || last >= BLOCKS)
		return;
	for (uint8_t b = first; b <= last; b++)
		device_write(flash, AT(b), BLOCK, blank, 0);
}
