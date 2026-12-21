/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "flash_regions.h"
#include "crc.h"
#include "debug.h"
#include "device.h"
#include "fault.h"
#include <string.h>

#define FLASH_MAP 0x0047E000u

#define MAP_AT (FLASH_MAP - IFLASH_ADDR)

extern uint32_t _sidata, _sdata, _edata, _sbss, _ebss, _sramfunc, _eramfunc;
/* how much of its region the application fills */
#define APP_SIZE                                       \
	((uint32_t)(uintptr_t)&_sidata - 0x00412000u + \
	 (uint32_t)((uintptr_t)&_edata - (uintptr_t)&_sdata))

static const struct region built_in[9] = {
	/* the map a tracker is made with */
	{ 1, "bootloader", 0x9030F197, 0, 0x400000, 0x12000, 0, 0 },
	{ 1, "ice40_image", 0xC2D5D7CF, 0x44000, 0x444000, 0x14000, 0, 0 },
	{ 1, "application", 0x82213DF2, 0x12000, 0x412000, 0x32000, 0, 0 },
	{ 1, "data_store", 0x8A13CD30, 0x7A000, 0x47A000, 0x2000, 0, 0 },
	{ 1, "stored_conf", 0xB52F018B, 0x7C000, 0x47C000, 0x2000, 0, 0 },
	{ 1, "descriptors", 0x55ECF3FB, 0x7E000, 0x47E000, 0x2000, 0x168, 0 },
	{ 1, "hardware_id", 0x9D625669, 0xC0FFEEEE, 0xC0FFEEEE, 0x200, 0, 0 },
	{ 1, "scratchpad", 0xAE605742, 0x58000, 0x458000, 0x22000, 0, 0 },
	{ 1, "reserved", 0x1AD0C114, 0x7A000, 0x47A000, 0, 0, 0 },
};
/* copy of the map in flash; bad entries take the built-in one */
static struct region map[9];

uint32_t region_get(uint8_t i, struct region *r)
{
	static struct region all[9];
	uint32_t got = 0;

	FAIL_IF(!r);
	int8_t h = device_open("flash_mcu");
	uint32_t e = device_read(h, MAP_AT, sizeof all, all, &got);
	FAIL_IF(e | device_close(h));
	FAIL_IF(got != sizeof all);
	*r = all[i];
	return sizeof *r;
}

static bool region_valid(const struct region *r)
{
	if (!r || !r->magic || !r->addr || r->magic == 0xAAAAAAAA ||
	    r->addr == 0xAAAAAAAA || r->size == 0xAAAAAAAA)
		return false;
	if (r->id != 1 || r->used == 0xFFFFFFFF)
		return false;
	for (int k = 0; k < 9; k++)
		if (r->magic == built_in[k].magic)
			return true;
	return false;
}

uint32_t region_size(uint32_t i, uint32_t *size)
{
	static const uint32_t sizes[9] = { 0x12000, 0x14000, 0x32000,
	                                   0x2000,  0x2000,  0x2000,
	                                   0x200,   0x22000, 0 };

	FAIL_IF(!size);

	if (i >= 10)
		return 1;
	if (i == 9) {
		*size = 0;
		return 1;
	}

	*size = sizes[i];
	return 0;
}

static void region_default(int8_t i)
{
	FAIL_IF(i >= 9);
	map[i] = built_in[i];

	if (i == 0)
		map[0].used = 0;
	else if (i == 2)
		map[2].used = APP_SIZE;
}

uint32_t region_set(uint8_t i, const struct region *r)
{
	FAIL_IF(!r);
	if (!r->magic || r->size != built_in[i].size ||
	    r->offset != built_in[i].offset || r->addr != built_in[i].addr)
		debug_log("FLSH: update [%s]\n", r->name);
	if (!memcmp(&map[i], r, sizeof *r))
		return sizeof *r;

	map[i] = *r;
	uint32_t done = 0;
	int8_t h = device_open("flash_mcu");
	uint32_t e = device_erase(h, MAP_AT, sizeof map, 0);
	e |= device_write(h, MAP_AT, sizeof map, map, &done);
	FAIL_IF(e | device_close(h));

	return done ? sizeof *r : 0;
}

static void code_regions_print(void)
{
	const struct {
		uintptr_t from, to;
		const char *name;
	} part[6] = {
		/* the RAM functions lie inside "RW" */
		{ 0x00412000, (uintptr_t)&_sidata, "RO code + data" },
		{ (uintptr_t)&_sdata, (uintptr_t)&_edata, "RW" },
		{ (uintptr_t)&_sbss, (uintptr_t)&_ebss, "ZI" },
		{ (uintptr_t)&_sramfunc, (uintptr_t)&_eramfunc, "RAMFUNCS" },
		{ (uintptr_t)&_ebss, 0x20027C00, "free RAM" },
		{ 0x20027C00, 0x20028000, "main() stack" },
	};

	debug_log("\n--- %u code regions ---\n", 6);
	for (int i = 0; i < 6; i++)
		debug_log("0x%08x - 0x%08x %-8d bytes %s\n",
		          (unsigned)part[i].from, (unsigned)part[i].to,
		          (int)(part[i].to - part[i].from), part[i].name);
}

static void regions_print(const uint32_t *m, int n)
{
	for (int i = 0; i < n; i++, m += 10)
		debug_log(
			"[ %12s ]: 0x%08x - 0x%08x (%6d of %6d bytes used) CRC: 0x%08x v%d\n",
			(const char *)(m + 1), (unsigned)m[5],
			(unsigned)(m[5] + m[7] - 1), (int)m[8], (int)m[7],
			(unsigned)m[9], (int)m[0]);
}

uint32_t regions_start(void)
{
	bool reset = false, fixed = false;

	for (int8_t i = 0; i < 9; i++) {
		region_get((uint8_t)i, &map[i]);
		if (region_valid(&map[i]))
			continue;

		debug_log("FLSH: %s invalid, init\n", built_in[i].name);
		region_default(i);
		reset = true;
	}

	code_regions_print();
	if (CoreDebug->DHCSR & 1) {
		struct region a;

		memset(&a, 0, sizeof a);
		region_get(R_APPLICATION, &a);
		a.used = APP_SIZE;
		uint32_t c = crc32((const void *)a.addr, APP_SIZE);
		if (a.crc != c) {
			a.crc = c;
			region_set(R_APPLICATION, &a);
			fixed = true;
		}
	}

	regions_print((const uint32_t *)FLASH_MAP, 9);
	if (fixed || reset)
		debug_log("FLSH: NOT updating regions\n");

	debug_log("\n");
	return 0;
}

void regions_show(void)
{
	for (int8_t i = 0; i < 9; i++) {
		region_get((uint8_t)i, &map[i]);
		if (!region_valid(&map[i])) {
			debug_log("[ %s ] invalid\n", built_in[i].name);
			break;
		}
	}

	code_regions_print();
	regions_print((const uint32_t *)FLASH_MAP, 9);
}

uint32_t region_clear(uint8_t i)
{
	struct region r;

	region_get(i, &r);
	r.used = r.crc = 0;

	return region_set(i, &r) ? 0 : 1;
}

bool region_copy(uint8_t to, uint8_t from)
{
	struct region d, s;

	region_get(to, &d);
	region_get(from, &s);
	if (d.size < s.used) {
		debug_log("FLSH: copy region fail (dst %i < src %i bytes)!\n",
		          (int)d.size, (int)s.used);
		return true;
	}

	uint32_t done = 0;
	int8_t h = device_open("flash_mcu");
	if (h == -1) {
		debug_log("FLSH: open fail\n");
		return true;
	}

	uint32_t e = device_erase(h, d.offset, d.size, &done);
	e |= device_write(h, d.offset, (s.used + 7) & ~7u, (const void *)s.addr,
	                  &done);
	device_close(h);

	if (e) {
		debug_log("FLSH: copy region fail\n");
		return true;
	}

	d.used = s.used;
	d.crc = crc32((const void *)d.addr, s.used);
	region_set(to, &d);

	return false;
}
