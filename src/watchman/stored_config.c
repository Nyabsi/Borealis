/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "stored_config.h"
#include "debug.h"
#include "device.h"
#include "eventlog.h"
#include "fault.h"
#include "flash.h"
#include "flash_regions.h"
#include "ticks.h"
#include "vrc.h"
#include "watchman.h"
#include <string.h>

#define FLASH_MAP 0x0047E000u
#define ENTRIES 9
#define STORED_CONF 4
#define CONF_MAGIC 0xB52F018Bu
#define CONF 0x0047C000u
#define CONF_SIZE 0x2000u
#define PIECE 62
#define AT(a) ((a) - IFLASH_ADDR)

static enum {
	CLOSED,
	READING,
	WRITING
} state;

static bool saving;
static int8_t flash = -1;
static uint16_t length;
/* pos and written_to are flash addresses */
static uint32_t pos, written_to, count, filled;
static uint8_t page[512] __attribute__((aligned(4)));

/* the flash map's entry */
static struct region conf_region;

static void update_map(uint32_t used)
{
	conf_region.used = used;
	region_set(STORED_CONF, &conf_region);
}

static void timed_out(uint32_t arg);

static void close(void)
{
	tick_cancel(timed_out, 0);
	debug_log("JSON: close after %d bytes\n", (int)count);

	if (saving) {
		debug_log("JSON: save %d bytes\n", length);
		update_map(length + 2);
		saving = false;
	}

	device_close(flash);
	state = CLOSED;
	flash = -1;
	vrc_resume();
}

static void timed_out(uint32_t arg)
{
	(void)arg;
	debug_log("JSON: time out\n");
	close();
}

static void read_at(uint32_t addr, void *to, uint32_t n)
{
	FAIL_IF(device_read(flash, AT(addr), n, to, 0));
}

static void open(uint32_t used, bool write)
{
	pos = written_to = CONF;
	count = filled = 0;
	memset(page, 0, sizeof page);
	flash = -1;

	if (!used) {
		length = 0;
		return;
	}

	vrc_suspend();
	flash = device_open("flash_mcu");

	if (write) {
		uint8_t unlock = 1;

		device_control(flash, FLASH_UNLOCK, 1, &unlock);
		device_erase(flash, AT(CONF), CONF_SIZE, 0);
	} else {
		read_at(CONF, &length, 2);
		pos += 2;
	}

	tick_after(timed_out, 3000, true, 0);
	debug_log("JSON: open for %s of %d bytes\n", write ? "write" : "read",
	          length);
}

bool stored_config_start(void)
{
	struct region *const rp = &conf_region;
#define r (*rp)
	r.magic = CONF_MAGIC;
	if (region_get(STORED_CONF, &r) != 0x28)
		return false;
	if (r.magic != CONF_MAGIC) {
		debug_log("JSON: re-init\n");
		r.id = 1;
		r.magic = CONF_MAGIC;
		r.offset = CONF - IFLASH_ADDR;
		r.addr = CONF;
		r.size = CONF_SIZE;
		r.used = 0;
		r.crc = 0;
		region_set(STORED_CONF, &r);
	}

	length = (uint16_t)r.used;
	debug_log("JSON: %d of %d bytes used\n", (int)r.used, (int)r.size);
	return true;
#undef r
}

bool stored_config_open(void)
{
	return state != CLOSED;
}

void stored_config_close(void)
{
	close();
}

void stored_config_report(uint8_t id, uint8_t out[63])
{
	for (int i = 0; i < 63; i++)
		out[i] = 0;

	if (state == CLOSED && id != WM_CONFIG_START)
		return;

	FAIL_IF(state == WRITING);
	if (state == CLOSED) {
		uint32_t used =
			((const volatile struct region *)FLASH_MAP)[STORED_CONF]
				.used;
		open(used == 0xFFFFFFFF ? 0 : used, false);

		if (length == 0 || length > CONF_SIZE - 64)
			length = 0xFFFF;

		out[0] = length >> 8;
		out[1] = length & 0xFF;

		if (length != 0xFFFF)
			state = READING;
		return;
	}

	/* the 2-byte length in front counts too */
	uint32_t n = length - count + 2;
	if (n > PIECE)
		n = PIECE;

	out[0] = n;
	read_at(pos, out + 1, n);
	pos += n;

	if (n != 2)
		count += n;
	if (count >= length)
		close();
}

static bool write(const uint8_t *data, uint32_t n)
{
	if (n != 2)
		count += n;
	if (count >= length)
		n -= count - length;
	while (n) {
		uint32_t part = sizeof page - filled;
		if (part > n)
			part = n;

		memcpy(page + filled, data, part);
		filled += part;
		data += part;
		n -= part;

		if (filled < sizeof page)
			continue;
		if (device_write(flash, AT(written_to), sizeof page, page, 0))
			debug_log("JSON: device_write %u bytes err\n",
			          (unsigned)sizeof page);

		written_to += sizeof page;
		filled = 0;
	}

	if (count >= length && filled) {
		device_read(flash, AT(written_to + filled),
		            sizeof page - filled, page + filled, 0);
		if (device_write(flash, AT(written_to), sizeof page, page, 0))
			debug_log("JSON: device_write %u bytes err\n",
			          (unsigned)filled);

		written_to += filled;
	}

	return count >= length;
}

void stored_config_set(uint8_t id, const uint8_t *data, uint8_t n)
{
	uint32_t size = 0;

	if (state == CLOSED && id != WM_CONFIG_START) {
		debug_log("JSON: Out of sequence request\n");
		return;
	}

	FAIL_IF(state == READING);
	if (state == CLOSED) {
		length = data[0] << 8 | data[1];
		saving = true;

		if (region_size(STORED_CONF, &size))
			return;
		if (length > size - 64) {
			debug_log("JSON overflow: %u bytes > %u free\n", length,
			          (unsigned)(size - 64));
			length = (uint16_t)(size - 64);
		}

		log_event(LOG_SETTINGS_SAVED);
		open(length, true);
		write((const uint8_t *)&length, 2);
		state = WRITING;
		pos += 2;
		return;
	}

	FAIL_IF((int)n - 2 > PIECE);
	if (pos - CONF + PIECE <= CONF_SIZE) {
		bool last = write(data + 1, PIECE);

		pos += PIECE;

		if (last)
			close();
	}
}
