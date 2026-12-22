/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "userdata.h"
#include "board_def.h"
#include "config.h"
#include "debug.h"
#include "device.h"
#include "crc.h"
#include "spi.h"
#include "vrc.h"
#include <string.h>
#include "userdata_types.h"

static const char name[] = "spi_flash";

static bool enabled(void)
{
#ifdef BOARD_SPI_FLASH
	return config_int(name, 0) != 0;
#else
	return false;
#endif
}

static struct {
	int8_t dev;

	/* the chip's first 24 bytes */
	struct {
		uint32_t magic, data, crc, size;
		uint16_t entries, index, name, unused;
	} h;
} ud = { .dev = -1 };

static uint32_t crc_of(uint32_t crc, uint32_t at, uint32_t n, uint32_t *out)
{
	uint8_t part[256];
	uint32_t got = 0, r;

	*out = crc;
	if (ud.dev == -1)
		return 1;
	do {
		uint32_t now = n > 0xFF ? 0x100 : n;
		if ((r = device_read(ud.dev, at, now, part, &got)) != 0)
			return r;

		*out = crc32_more(*out, part, now);
		at += now;
		n -= now;
	} while (n);
	return 0;
}

static uint32_t ud_start(void)
{
	uint32_t got = 0, crc = 0, r;

	if (!enabled() || (ud.dev = device_open(name)) == -1)
		return 9;
	if ((r = device_read(ud.dev, 0, 0x18, &ud.h, &got)) != 0)
		return r;
	if (ud.h.magic != 0x85736572)
		return 5;
	if ((r = crc_of(0, 0xC, ud.h.data - 0xC, &crc)) != 0)
		return r;
	return ud.h.crc == crc ? 0 : 1;
}

static uint32_t ud_entry(uint16_t i, struct entry *e)
{
	uint32_t got = 0, r;

	if (ud.dev == -1 || ud.h.entries <= i)
		return 1;
	if ((r = device_read(ud.dev, ud.h.index + (uint32_t)i * 16, 16, e,
	                     &got)) != 0)
		return r;
	return got == 16 ? 0 : 1;
}

static uint32_t ud_name(const struct entry *e, char *to, uint32_t n)
{
	uint32_t got = 0;

	if (ud.dev == -1)
		return 9;
	return device_read(ud.dev, (uint32_t)ud.h.name + e->name, n, to, &got);
}

static uint32_t ud_find(const char *wanted, struct entry *e)
{
	char text[64];
	uint32_t r;

	for (int i = 0; ud.h.entries > i; i++) {
		memset(text, 0, sizeof text);
		if ((r = ud_entry((uint16_t)i, e)) != 0)
			return r;
		if ((r = ud_name(e, text,
		                 e->name_size < 0x40 ? e->name_size : 0x40)) !=
		    0)
			return r;
		if (!strcmp(text, wanted))
			return 0;
	}

	return 10;
}

static void ud_print(const struct entry *e)
{
	static char text[65];

	memset(text, 0, sizeof text);
	ud_name(e, text, e->name_size + 1u < 0x40 ? e->name_size + 1u : 0x40);
	debug_log(
		"%s: crc: 0x%08x; data: 0x%08x (size: 0x%08x); name: 0x%04x (size: 0x%04x)\r\n",
		text, (unsigned)e->crc, (unsigned)e->data, (unsigned)e->size,
		e->name, e->name_size);
}

static void ud_header(void)
{
	debug_log(
		"Header:\n  magic: 0x%08x\n  data: 0x%08x\n  crc: 0x%08x\n  size: 0x%08x\n  entries: %d\n  index: 0x%04x\n  name: 0x%04x\r\n",
		(unsigned)ud.h.magic, (unsigned)ud.h.data, (unsigned)ud.h.crc,
		(unsigned)ud.h.size, ud.h.entries, ud.h.index, ud.h.name);
}

void userdata_command(int argc, char **argv)
{
	struct entry e;
	uint32_t r;

	if (argc == 1) {
		debug_printf(
			"%s",
			"user_data header       header information\nuser_data entry <name> information on the named entry\n"
			"user_data all          information the header and all entries\n");
		return;
	}

	if (ud.dev == -1) {
		r = ud_start();
		debug_printf("User data init: %d\n", (int)r);

		if (r)
			return;
	}

	if (!strcmp(argv[1], "header"))
		ud_header();
	else if (!strcmp(argv[1], "entry")) {
		if (argc != 3) {
			debug_printf("name needed\n");
			return;
		}

		r = ud_find(argv[2], &e);
		if (!r)
			ud_print(&e);
		else if (r == 10)
			debug_printf("No entry '%s'\n", argv[2]);
		else
			debug_printf("Access err: %d\n", (int)r);
	} else if (!strcmp(argv[1], "all")) {
		ud_header();
		debug_printf("\n");

		for (int i = 0; ud.h.entries > i; i++) {
			if (ud_entry((uint16_t)i, &e))
				debug_printf("Access err: %d\n", i);
			else
				ud_print(&e);
		}
	}
}

static struct {
	int8_t dev;
	uint32_t at, size;
} raw = { .dev = -1 };

static uint8_t piece[63];

static bool raw_there(void)
{
	if (raw.dev == -1 && enabled())
		raw.dev = device_open(name);
	return raw.dev != -1;
}

bool userdata_begin(void)
{
	raw.at = 0;
	if (raw_there() && device_size(raw.dev, &raw.size) == 0)
		return true;

	raw.size = 0;
	return false;
}

uint32_t userdata_size(void)
{
	if (!raw.size)
		userdata_begin();
	return raw.size;
}

bool userdata_piece(const uint8_t **p) /* the 63 bytes last read */
{
	*p = piece;
	return raw_there();
}

bool userdata_next(void)
{
	uint32_t got = 0;

	if (!raw_there())
		return false;

	memset(piece, 0, sizeof piece);
	if (raw.at >= raw.size)
		return true;
	if (device_read(raw.dev, raw.at,
	                raw.size - raw.at < 0x3F ? raw.size - raw.at : 0x3F,
	                piece, &got))
		return false;

	raw.at += got;
	return true;
}

bool userdata_seek(uint32_t at)
{
	raw.at = at;
	return true;
}

bool userdata_write(const uint8_t *r, uint32_t n)
{
	uint32_t done = 0;

	if (!raw_there())
		return false;

	memcpy(piece, r + 2, n);
	if (device_write(raw.dev, raw.at, n, piece, &done) || done != n)
		return false;

	raw.at += done;
	return true;
}

static struct {
	int8_t dev;
	uint32_t at, sent, back;
} t = { .dev = -1 };

static void t_close(void)
{
	if (t.dev != -1)
		device_close(t.dev);

	t.dev = -1;
}

bool userdata_update_start(void) /* true if it failed */
{
	uint32_t size = 0, done = 0;

	if (!enabled() || (t.dev = device_open(name)) == -1)
		goto failed;
	if (device_size(t.dev, &size))
		return false;

	size = config_int("user_data_erase_size", size);
	debug_log("LWU: Starting SPI Flash erase (0x%x bytes)\n",
	          (unsigned)size);
	/* no commands meanwhile; stays so if the erase fails */
	vrc_accept(false);

	if (device_erase(t.dev, 0, size, &done))
		goto failed;

	vrc_accept(true);
	debug_log("LWU: Finished SPI Flash erase\n");

	if (done != size)
		goto failed;

	t.at = t.sent = t.back = 0;
	return false;
failed:
	t_close();
	debug_log("LWU: SPI Flash err\n");

	return true;
}

bool userdata_update_write(const uint8_t *data, uint32_t n)
{
	uint8_t back[64];
	uint32_t count = 0;

	if (n > 0x32)
		goto failed;

	vrc_update_state(UPDATE_BUSY);
	if (device_write(t.dev, t.at, n, data, &count) || count != n)
		goto failed;

	t.sent = crc32_more(t.sent, data, count);
	if (device_read(t.dev, t.at, n, back, &count) || count != n)
		goto failed;

	t.at += count;
	t.back = crc32_more(t.back, data, count);
	return false;
failed:
	t_close();
	debug_log("LWU: SPI Flash err\n");

	return true;
}

bool userdata_update_finish(uint32_t check)
{
	t_close();
	if (check == t.sent && check == t.back) {
		debug_log("LWU: SPI Flash\n");
		return false;
	}

	debug_log(
		"LWU: Bad CRC on SPI Flash (0x%x host, 0x%x calculated, 0x%x readback)\n",
		(unsigned)check, (unsigned)t.sent, (unsigned)t.back);
	return true;
}

struct __attribute__((packed)) lived {
	uint8_t kind;
	uint32_t writes, seconds, crc;
};

static struct {
	bool started, on;
	int8_t dev;
	uint32_t ticks; /* seconds since the last write */
	struct lived now;
	uint32_t size, sector, place, from;
} life;

static uint32_t sum(const struct lived *v)
{
	struct lived c = *v;

	c.crc = 0;

	return crc32_more(0, &c, sizeof c);
}

void userdata_life_start(void) /* find the newest record */
{
	struct lived v;
	uint32_t got = 0;

	if (life.started)
		return;

	memset(&life, 0, sizeof life);
	life.started = true;

	if (!enabled())
		return;

	life.dev = device_open(name);
	if (life.dev == -1)
		goto failed;

	device_size(life.dev, &life.size);
	life.place = 0x100;
	life.sector = 0x1000;
	life.from = life.size - 0x8000;

	for (uint16_t i = 0; i < 0x80; i++) {
		if (device_read(life.dev, life.from + i * life.place, sizeof v,
		                &v, &got) ||
		    got != sizeof v)
			goto failed;
		if (v.kind < 1 || v.kind > 3 || sum(&v) != v.crc ||
		    v.writes < life.now.writes)
			continue;
		if (v.kind == 3)
			life.now = v;
		else { /* older forms of the record */
			life.now.kind = 3;
			life.now.writes = v.writes;
			life.now.seconds = v.seconds;
			life.now.crc = sum(&life.now);
		}
	}

	life.on = true;
	debug_log("[Log] SPI Flash log init (%i write cnt, %i run time)\n",
	          (int)life.now.writes, (int)life.now.seconds);
	return;
failed:
	debug_log("[Log] SPI Flash log init errors!\n");
}

static void __attribute__((noinline)) life_write(void)
{
	uint8_t old[13];
	uint32_t got = 0, r, slot = life.now.writes & 0x7F,
		 at = life.from + slot * life.place;

	if (!life.on)
		return;

	r = device_read(life.dev, at, sizeof old, old, &got);
	if (!r && got != sizeof old)
		r = 1;

	/* not empty, so erase its sector and 15 other places with it */
	if (!r && memcmp(old, spi_ones, sizeof old)) {
		r = device_erase(life.dev,
		                 life.from + (slot >> 4) * life.sector,
		                 life.sector, &got);
		if (!r && got != life.sector)
			r = 1;
	}

	if (!r) {
		life.now.kind = 3;
		life.now.writes++;
		life.now.crc = sum(&life.now);
		r = device_write(life.dev, at, sizeof life.now, &life.now,
		                 &got);
		if (!r && got != sizeof life.now)
			r = 1;
		if (!r)
			return;
	}

	debug_log("[Log] err writing spi entry: %i\n", (int)r);
}

void userdata_life_second(void)
{
	bool minute = ++life.ticks % 60 == 0;

	life.now.seconds++;

	if (minute) {
		life.ticks = 0;
		life_write();
	}
}
