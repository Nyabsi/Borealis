/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 *	YusufOzmen01 <yusufmarquina@gmail.com>
 */

#include "device.h"
#include "bq27xxx.h"
#include "config.h"
#include "debug.h"
#include "eventlog.h"
#include "fault.h"
#include "flash.h"
#include "flash_regions.h"
#include "crc.h"
#include "i2c.h"
#include "lds.h"
#include <delay.h>
#include <stdlib.h>
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "bq27xxx_types.h"

#define MISSING 0xFFFF /* the chip doesn't have it */

/* places in a chip's commands */
enum {
	C_CONTROL = 0,
	C_TEMPERATURE = 1,
	C_VOLTAGE = 2,
	C_FLAGS = 3,
	C_REMAINING = 6,
	C_AVERAGE_CURRENT = 8,
	C_HEALTH = 0x0A,
	C_HEALTH_STATUS = 0x0B,
	C_PERCENT = 0x0C,
	C_INSIDE_TEMPERATURE = 0x0D,
	C_CYCLES = 0x20
};

/* places in its controls, requests to C_CONTROL */
enum {
	Q_STATUS = 0,
	Q_TYPE = 1,
	Q_FIRMWARE = 2,
	Q_CLEAR_HIBERNATE = 8,
	Q_RESET = BQ27_RESET,
	Q_DM_CODE = 0x0B,
	Q_SETUP_BEGIN = 0x0C,
	Q_SETUP_END = 0x10,
	Q_DF_CODE = 0x16
};

/* flags */
enum {
	F_LOW = 0x02,
	F_SETUP = 0x10,
	F_FORGOT = 0x20,  /* it had no power and lost its settings */
	F_MEASURED = 0x80 /* it read the battery's resting voltage */
};

#define STARTED 0x80 /* in its status */

/* registers for its settings, a block at a time */
enum {
	DATA_CLASS = 0x3E,
	DATA_BLOCK = 0x3F,
	BLOCK_DATA = 0x40,
	BLOCK_SUM = 0x60,
	BLOCK_CONTROL = 0x61
};

/* errors */
enum {
	BAD = 3,
	TIMED_OUT = 0x0D,
	NOT_READY = 0x12,
	UNSUPPORTED = 0x15
};

/* a set of settings */
enum {
	SET_NUMBER = 0x02,
	SET_PIECES = 0x0F,
	SET_LENGTH = 0x10,
	SET_CRC = 0x12,
	SET_HEAD = 0x16 /* then the pieces */
};

/* for set_number() */
enum {
	N_CAPACITY = 0,
	N_ENERGY = 1,
	N_TERMINATE_VOLTAGE = 2,
	N_TAPER_RATE = 3,
	N_DM_CODE = 4
};

#define DEFAULT_SET 0x37

/* what Q_TYPE says */
enum {
	TYPE_421 = 0x421,
	TYPE_520 = 0x520
};

static const uint16_t commands_421[36] = {
	0x00, 0x02,   0x04,   0x06,   0x08,   0x0A,   0x0C,   0x0E,   0x10,
	0x12, 0x20,   0x21,   0x1C,   0x1E,   0x28,   0x2A,   0x2C,   0x2E,
	0x30, 0x3A,   0x3C,   0x3E,   0x3F,   0x40,   0x60,   0x61,   0x14,
	0x18, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
};
static const uint16_t controls_421[24] = {
	0x00, 0x01, 0x02, 0x07,   0x08,   0x0C,   0x0D,   0x11,
	0x12, 0x20, 0x41, 0x04,   0x13,   0x1B,   0x1C,   0x23,
	0x42, 0x43, 0x44, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
};
static const uint16_t commands_520[36] = {
	0x00,   0x06, 0x08, 0x0A, 0x0C, 0x0E, 0x10, 0x12, 0x14,
	0x18,   0x1C, 0x1D, 0x20, 0x28, 0x6C, 0x6E, 0x70, 0x72,
	0x74,   0x2C, 0x2E, 0x3E, 0x3F, 0x40, 0x60, 0x61, 0xFFFF,
	0xFFFF, 0x02, 0x04, 0x16, 0x1A, 0x1E, 0x22, 0x2A, 0x6A,
};
static const uint16_t controls_520[24] = {
	0x00,   0x01,   0x02,   0x07,   0x08,   0x0D,   0x0E,   0x11,
	0x12,   0x20,   0x41,   0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
	0xFFFF, 0xFFFF, 0xFFFF, 0x0C,   0x13,   0x14,   0x1F,   0x21,
};
static const struct chip bq27421 = { BQ27421, "bq27421", commands_421,
                                     controls_421 };
static const struct chip bq27520 = { BQ27520, "bq27520", commands_520,
                                     controls_520 };

static struct {
	uint8_t ok, dev;
	const struct chip *chip;
} g = { 0, 0xFF, 0 };

uint8_t bq27_read(uint8_t reg, void *to, uint32_t n)
{
	uint8_t r = 1;

	FAIL_IF(g.dev == 0xFF);

	for (int tries = 15; tries > 0 && r; tries--) {
		r = i2c_dev_read(g.dev, reg, to, n);
		delay_us(200);
	}

	return r;
}

uint8_t bq27_write(uint8_t reg, const void *from, uint32_t n)
{
	uint8_t r = 1;

	FAIL_IF(g.dev == 0xFF);

	for (int tries = 15; tries > 0 && r; tries--) {
		r = i2c_dev_write(g.dev, reg, from, n);
		delay_us(200);
	}

	return r;
}

static uint8_t ready(void)
{
	return g.ok && g.chip ? 0 : NOT_READY;
}

static uint8_t has_command(uint32_t i)
{
	return i >= 36 ? BAD : g.chip->commands[i] == MISSING ? UNSUPPORTED : 0;
}

static uint8_t has_control(uint32_t i)
{
	return i >= 24 ? BAD : g.chip->controls[i] == MISSING ? UNSUPPORTED : 0;
}

uint16_t bq27_command(uint32_t i) /* 0 if it can't */
{
	uint16_t v;
	uint8_t r;

	if (ready() || has_command(i))
		return 0;
	if ((r = bq27_read((uint8_t)g.chip->commands[i], &v, 2))) {
		debug_log("bq27xxx: read error: %d\n", r);
		return 0;
	}

	return v;
}

static uint8_t command_bytes(uint32_t i, void *to, uint32_t n)
{
	uint8_t r;
	if ((r = ready()) || (r = has_command(i)))
		return r;
	if ((r = bq27_read((uint8_t)g.chip->commands[i], to, n)))
		debug_log("bq27xxx: read error: %d\n", r);
	return r;
}

uint8_t bq27_tell(uint32_t i) /* a control request with no answer */
{
	uint16_t v;
	uint8_t r;
	if ((r = ready()) || (r = has_control(i)))
		return r;

	v = g.chip->controls[i];
	if ((r = bq27_write((uint8_t)g.chip->commands[C_CONTROL], &v, 2)))
		debug_log("bq27xxx: write error: %d\n", r);
	return r;
}

uint16_t bq27_control(uint32_t i) /* 0 if it can't */
{
	uint16_t v;
	uint8_t r;

	if (ready() || has_control(i))
		return 0;

	v = g.chip->controls[i];
	if ((r = bq27_write((uint8_t)g.chip->commands[C_CONTROL], &v, 2))) {
		debug_log("bq27xxx: write error: %d\n", r);
		return 0;
	}

	if ((r = bq27_read((uint8_t)g.chip->commands[C_CONTROL], &v, 2))) {
		debug_log("bq27xxx: read error: %d\n", r);
		return 0;
	}

	return v;
}

uint16_t bq27_temperature(void)
{
	return bq27_command(C_TEMPERATURE);
}

uint16_t bq27_millivolts(void)
{
	return bq27_command(C_VOLTAGE);
}

uint16_t bq27_flags(void)
{
	return bq27_command(C_FLAGS);
}

uint16_t bq27_remaining_mah(void)
{
	return bq27_command(C_REMAINING);
}

uint16_t bq27_average_ma(void)
{
	return bq27_command(C_AVERAGE_CURRENT);
}

uint16_t bq27_percent(void)
{
	return bq27_command(C_PERCENT);
}

uint16_t bq27_inside_temp(void)
{
	return bq27_command(C_INSIDE_TEMPERATURE);
}

uint16_t bq27_cycles(void)
{
	return bq27_command(C_CYCLES);
}

uint16_t bq27_status(void)
{
	return bq27_control(Q_STATUS);
}

uint16_t bq27_firmware(void)
{
	return bq27_control(Q_FIRMWARE);
}

uint8_t bq27_type(void)
{
	return g.chip ? g.chip->type : 0;
}

bool bq27_percent_known(void)
{
	static bool known;

	if (g.chip != &bq27421)
		return true;

	uint16_t flags = bq27_flags();

	if (!flags) /* it did not answer */
		return false;

	/* some never say started, and the voltage flag drops at rest */
	if (flags & (F_FORGOT | F_SETUP))
		known = false;
	else if (!known)
		known = (flags & F_MEASURED) || (bq27_status() & STARTED);

	return known;
}

bool bq27_ok(void)
{
	return g.ok;
}

void bq27_set_ok(bool ok)
{
	g.ok = ok;
}

bool bq27_low(uint16_t flags) /* the gauge's "battery low" flag */
{
	return g.chip && (g.chip->type == BQ27421 || g.chip->type == BQ27520) &&
	       (flags & F_LOW);
}

static uint16_t health(void)
{
	uint8_t v = 0;
	return command_bytes(C_HEALTH, &v, 1) ? 0xFF : v;
}

static uint16_t health_status(void)
{
	uint8_t v = 0;
	if (command_bytes(C_HEALTH_STATUS, &v, 1) || v > 3)
		return 4;
	return v;
}

void bq27_report(uint16_t out[30])
{
	static const uint8_t first[5] = { 0, 1, 2, 4, 0x16 };
	static const uint8_t then[13] = { 0x1C, 0x1D, 1, 2,    3, 4,   5,
	                                  6,    7,    8, 0x1E, 9, 0x1F };
	static const uint8_t last[10] = { 0x20, 0xC,  0x21, 0xD,  0x22,
	                                  0x13, 0x14, 0xF,  0x11, 0x12 };
	int n = 0;

	for (unsigned i = 0; i < sizeof first; i++)
		out[n++] = bq27_control(first[i]);
	for (unsigned i = 0; i < sizeof then; i++)
		out[n++] = bq27_command(then[i]);

	out[n++] = health();
	out[n++] = health_status();

	for (unsigned i = 0; i < sizeof last; i++)
		out[n++] = bq27_command(last[i]);
}

void bq27_print(void)
{
	if (!g.chip) {
		debug_log("bq27xxx fuel gauge not initialized\n");
		return;
	}

	debug_log("Fuel gauge: %s\n", g.chip->name);
	if (g.chip->type == BQ27421) {
		unsigned v = bq27_control(Q_DM_CODE);

		debug_log("DM Code:    %u (0x%04x)\n", v, v);
	} else {
		unsigned v = bq27_control(Q_DF_CODE);

		debug_log("DF Code:    %u (0x%04x)\n", v, v);
	}

	bq27_flags();
	bq27_command(0x13);
}

const char *bq27_type_name(uint32_t type)
{
	return type == NO_GAUGE ? "INVALID" :
	       type == BQ27421  ? "bq27421" :
	       type == BQ27520  ? "bq27520" :
	                          "UNKNOWN";
}

static uint8_t wait_setup(bool in) /* up to 2 s for the set-up mode flag */
{
	for (int i = 0; i < 100; i++) {
		bool flag = bq27_flags() & F_SETUP;
		if (flag == in)
			return 0;

		vTaskDelay(20);
	}

	return TIMED_OUT;
}

static uint8_t unseal(void)
{
	static const uint8_t key[2] = { 0x00, 0x80 };
	uint8_t r = bq27_write(0, key, 2);
	return r ? r : bq27_write(0, key, 2);
}

static uint8_t setup_begin(void)
{
	static const uint8_t zero = 0;
	uint8_t r;
	if ((r = unseal()) || (r = bq27_tell(Q_SETUP_BEGIN)) ||
	    (r = wait_setup(true)))
		return r;
	return bq27_write(BLOCK_CONTROL, &zero, 1);
}

static uint8_t setup_end(void)
{
	uint8_t r = bq27_tell(Q_SETUP_END);
	return r ? r : wait_setup(false);
}

static uint8_t set_number(uint32_t which, uint32_t value)
{
	/* class, block * 32 + place, bytes */
	static const uint8_t where[10][3] = {
		{ 0x52, 0x0A, 2 }, { 0x52, 0x0C, 2 }, { 0x52, 0x10, 2 },
		{ 0x52, 0x1B, 2 }, { 0x40, 0x03, 1 }, { 0x44, 0x09, 2 },
		{ 0x50, 0x0B, 2 }, { 0x50, 0x18, 2 }, { 0x50, 0x1A, 2 },
		{ 0x50, 0x21, 1 }
	};
	uint8_t r, sum = 0, b, block, place;
	uint32_t old = 0;
	int n;

	if (which >= 10)
		return BAD;

	block = where[which][1] >> 5;
	place = where[which][1] & 0x1F;
	n = where[which][2];

	if ((r = setup_begin()) ||
	    (r = bq27_write(DATA_CLASS, &where[which][0], 1)) ||
	    (r = bq27_write(DATA_BLOCK, &block, 1)) ||
	    (r = bq27_read(BLOCK_SUM, &sum, 1)))
		return r;
	for (int i = 0; i < n; i++) {
		if ((r = bq27_read((uint8_t)(BLOCK_DATA + place + i), &b, 1)))
			return r;

		old |= (uint32_t)b << ((n - i) * 8 - 8);
	}

	for (int i = 0; i < n; i++) {
		b = (uint8_t)(value >> ((n - i) * 8 - 8));
		if ((r = bq27_write((uint8_t)(BLOCK_DATA + place + i), &b, 1)))
			return r;
	}

	/* the block's checksum, with the old bytes swapped for the new */
	sum = (uint8_t)(0xFF - sum);

	for (int i = 0; i < n; i++)
		sum = (uint8_t)(sum - (uint8_t)(old >> (i * 8)) +
		                (uint8_t)(value >> (i * 8)));

	sum = (uint8_t)(0xFF - sum);
	return bq27_write(BLOCK_SUM, &sum, 1);
}

/* A set of settings is 22 bytes (number at 2, pieces at 15, length at 16, CRC-32 at 18), then
 * pieces of class, block, place, length and up to 32 bytes. */
static uint16_t piece_number;

static const uint8_t *next_piece(const uint8_t *set, const uint8_t *piece)
{
	if (!set)
		return 0;
	if (!piece) {
		piece_number = 0;
		return set + SET_HEAD;
	}

	piece_number = (uint16_t)(piece_number + 1u < set[SET_PIECES] ?
	                                  piece_number + 1 :
	                                  set[SET_PIECES]);
	return piece_number == set[SET_PIECES] ? 0 : piece + piece[3] + 4;
}

bool bq27_set_bad(const uint8_t *set)
{
	uint16_t length;
	uint32_t crc;
	const uint8_t *p = 0;

	if (!set || set[0] != 0 || set[1] != 1)
		return true;

	memcpy(&length, set + SET_LENGTH, 2);
	memcpy(&crc, set + SET_CRC, 4);
	if (crc32(set + SET_HEAD, length) != crc)
		return true;

	int32_t left = length;
	while ((p = next_piece(set, p))) {
		left -= p[3] + 4;
		if (p[3] > 0x20 || p[2] + p[3] > 0x20)
			return true;
	}

	return left != 0;
}

static uint8_t set_write(const uint8_t *set)
{
	uint8_t r, block[0x20], sum;
	const uint8_t *p = 0;

	if (!set)
		r = BAD;
	else if (bq27_set_bad(set))
		r = 1;
	else if (bq27_type() != BQ27421)
		r = 4;
	else if (!(r = setup_begin()))
		while ((p = next_piece(set, p))) {
			if ((r = bq27_write(DATA_CLASS, p, 1)) ||
			    (r = bq27_write(DATA_BLOCK, p + 1, 1)))
				break;

			memset(block, 0, sizeof block);
			memcpy(block, p + 4, p[3]);

			if ((r = bq27_write((uint8_t)(BLOCK_DATA + p[2]), block,
			                    sizeof block)))
				break;

			sum = 0;
			for (unsigned i = 0; i < sizeof block; i++)
				sum = (uint8_t)(sum + block[i]);

			sum = (uint8_t)(0xFF - sum);
			if ((r = bq27_write(BLOCK_SUM, &sum, 1)))
				break;
		}
	setup_end();

	return r;
}

static void settings_check(void)
{
	static uint8_t store[BQ27_SET_MOST];
	const uint8_t *set = 0;
	uint8_t head[SET_HEAD];
	uint32_t number = bq27_control(Q_DM_CODE);
	bool from_store = false, none_stored = false, good = false;

	debug_log("BM: FG DM Code: %i\n", (int)number);
	uint32_t want = number;
	uint16_t flags = bq27_flags();
	bool forgot = flags & F_FORGOT;

	if (lds_read(LDS_GAUGE, LDS_GAUGE, 0, head, sizeof head)) {
		if (!forgot && head[SET_NUMBER] == number)
			goto check;

		debug_log(
			"BM: FG cfg err. Loading golden. golden=%i; active=%i; flags=0x%04x (itpor=%i)\n",
			head[SET_NUMBER], (int)number, flags, forgot);
		uint16_t length;
		memcpy(&length, head + SET_LENGTH, 2);
		from_store = true;
		want = head[SET_NUMBER];
		if (length + (unsigned)SET_HEAD > sizeof store)
			goto none;
		if (!lds_read(LDS_GAUGE, LDS_GAUGE_LAST, 0, store,
		              length + (unsigned)SET_HEAD))
			goto done;

		set = store;
		if (bq27_set_bad(set))
			goto none;
		if (unseal() || bq27_tell(Q_RESET) || set_write(set))
			goto done;
		goto check;
	}
none:
	debug_log("BM: no bq27421 cfg in LDS\n");
	none_stored = true;

	if (!forgot && number == DEFAULT_SET)
		goto check;

	want = DEFAULT_SET;
	debug_log("BM: loading default (%i)!\n", DEFAULT_SET);

	if (unseal() || bq27_tell(Q_RESET) || bq27_tell(Q_CLEAR_HIBERNATE))
		goto done;
	if (set_number(N_CAPACITY,
	               config_int("bq27421_design_capacity", 550)) ||
	    set_number(N_ENERGY, config_int("bq27421_design_energy", 2035)) ||
	    set_number(N_TERMINATE_VOLTAGE,
	               config_int("bq27421_terminate_voltage", 3100)) ||
	    set_number(N_TAPER_RATE, config_int("bq27421_taper_rate", 43)) ||
	    set_number(5, 2200) || set_number(6, 60) || set_number(7, 100) ||
	    set_number(8, 18000) || set_number(9, 25) ||
	    set_number(N_DM_CODE, want))
		goto done;

	setup_end();
check:
	good = bq27_control(Q_DM_CODE) == want;
done:
	if (from_store || none_stored)
		log_gauge_settings(from_store, none_stored, good);

	debug_log(good ? "BM: bq27421 cfg OK\n" :
	                 "BM: ERROR programing bq27421!\n");
}

bool bq27_start(void)
{
	g.ok = 1;
	g.chip = &bq27421;
	g.dev = i2c_device("bq27xxx");
	if (g.dev != 0xFF) {
		uint16_t kind = bq27_control(Q_TYPE);
		if (kind == TYPE_421) {
			g.chip = &bq27421;
			settings_check();
			goto found;
		}

		if (kind == TYPE_520) {
			g.chip = &bq27520;
			goto found;
		}
	}

	g.ok = 0;
	g.chip = 0;
	debug_log("bq27xxx: error\n");
	return false;
found:
	debug_log("bq27xxx: %s OK\n", g.chip->name);

	return true;
}
