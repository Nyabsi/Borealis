/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "trackpad.h"
#ifdef BOARD_TRACKPAD
#include "trackpad_measure.h"
#include "cirque.h"
#include "config.h"
#include "debug.h"
#include "inputs.h"
#include "lds.h"
#include "spi.h"
#include "vrc.h"
#include <string.h>

static const struct tp_geo tp_geo = { 8, 8, 4, 0, 0x48, 0x10, 0x40 };
static const struct tp_pins tp_pins8 = { 0xFF000000, 0x000000FF, 0xA, 0xC, 0xF,
                                         0x18,       8,          8,   0 };
static const struct tp_pins tp_pins4 = { 0xFF000000, 0x000000FF, 0xA, 0xC, 0xF,
                                         0x18,       8,          4,   0 };
static const uint32_t tp_pattern[8] = { 0x5F, 0xF5, 0x93, 0xC6,
                                        0xAF, 0xFA, 0x9C, 0xC9 };
static const uint8_t tp_pairs8[32] = { 0, 0, 0, 4, 1, 0, 1, 4, 2, 0, 2,
                                       4, 3, 0, 3, 4, 4, 0, 4, 4, 5, 0,
                                       5, 4, 6, 0, 6, 4, 7, 0, 7, 4 };
static const uint8_t tp_pairs4[16] = { 0, 0, 1, 0, 2, 0, 3, 0,
                                       4, 0, 5, 0, 6, 0, 7, 0 };

static const struct trackpad_driver *const driver = BOARD_TRACKPAD;

static struct {
	uint8_t kind;             /* the setting "trackpad" */
	uint8_t dev;              /* which of the two chips */
	volatile uint8_t waiting; /* lists sent and not yet looked at */
	uint8_t list[2][18][24];  /* sent; answers replace the first 8 bytes */
	volatile uint8_t taking;
	uint8_t giving;
	struct tp_pad pad;
	struct tp_ctx ctx;
	struct tp_lay lay;
	bool started;
} tp;

/* The picture and the raw answers. Outside tp, so starting again does not clear them. */
static int16_t tp_raw[64], tp_stage[64];

static void tp_done(uint32_t failed, void *arg)
{
	(void)arg;
	if (!tp.waiting)
		return;
	if (!failed) {
		vrc_pad();
		return;
	}

	tp.waiting--;
	if (++tp.taking >= 2)
		tp.taking = 0;
}

bool trackpad_start(void)
{
	int8_t place;

	memset(&tp, 0, sizeof tp);
	tp.kind = (uint8_t)config_int("trackpad", 0);
	place = board_place(F_TRACKPAD);
	if (!tp.kind || place == -1 ||
	    (tp.dev = cirque_start(SPI_CIRQUE)) == 0xFF)
		return false;

	static const struct tp_chip chip = { { 0x90, 0x0C, 0x02, 0x08 },
	                                     0,
	                                     0,
	                                     0x91,
	                                     0,
	                                     0xFFFFFFFF,
	                                     0xCCCCCCCC,
	                                     0xAAAAAAAA,
	                                     2 };
	bool small = false;
	tp.pad.chip = chip;

	if (tp.kind >= 10)
		return false;
	if (tp.kind > 1) {
		tp.pad.chip.h[2] = 0xA3;
		tp.pad.chip.a = 0x92;
	}

	if (tp.kind > 3)
		small = true;

	tp.pad.steps = small ? 10 : 0x12;
	tp.pad.cols = 8;
	tp.pad.rows = small ? 4 : 8;
	tp.pad.raw[0] = tp_raw;
	tp.pad.stage = tp_stage;
	tp.pad.ctx = &tp.ctx;
	tp.pad.wires = tp.kind;
	tp.lay.by_row = 1;
	tp.lay.halve = 2;
	tp.lay.flip = !small;
	tp.lay.reverse = !small;
	tp.lay.pattern = tp_pattern;
	tp.lay.pairs = small ? tp_pairs4 : tp_pairs8;
	tp.lay.n = 8;
	tp.lay.d = small ? 4 : 8;
	tp.lay.e = 4;
	tp.lay.f = small ? 1 : 2;
	tp.lay.frame = 0;
	tp.ctx.geo = &tp_geo;
	tp.ctx.pins = small ? &tp_pins4 : &tp_pins8;
	tp.ctx.lay = &tp.lay;

	driver->start(&tp.pad, tp.kind);
	tp.started = true;
	return true;
}

void trackpad_calibrate(void)
{
	if (driver->calibrate)
		driver->calibrate(&tp.pad);
}

void trackpad_command(const char *what)
{
	if (!strcmp(what, "debug"))
		tp.pad.show_xyz = !tp.pad.show_xyz;
	else if (!strcmp(what, "debug_raw"))
		tp.pad.show_raw = !tp.pad.show_raw;
	else if (!strcmp(what, "save_cal")) {
		debug_log("Trackpad: Scheduling calibration update\n");
		trackpad_calibrate();
	} else if (!strcmp(what, "clear_cal")) {
		lds_erase(0, 0);
		debug_log(
			"Trackpad: Stored calibration erased. Please reset the device.\n");
	}
}

void trackpad_tick(void)
{
	struct tp_pad *p = &tp.pad;
	struct cirque_req q;

	if (!tp.started || tp.waiting >= 2)
		return;

	p->chip.last = (uint8_t)((p->chip.last & 3) | 0x94);
	p->chip.h[1] |= 8;

	for (uint8_t i = 0; i < p->steps; i++) {
		struct tp_step t = { p->chip.a,
		                     p->chip.b,
		                     { p->chip.w0, p->chip.w1, p->chip.w2 } };

		tp_step_lines(p->wires, p->ctx, i, &t);
		p->chip.a = t.a;
		p->chip.b = t.b;
		p->chip.w0 = t.w[0];
		p->chip.w1 = t.w[1];
		p->chip.w2 = t.w[2];
		cirque_pack(&p->chip, tp.list[tp.giving][i], i ? 1 : 0);
	}

	q.list = tp.list[tp.giving][0];
	q.n = p->steps;
	q.kind = 1;
	q.done = tp_done;
	q.arg = 0;
	if (!cirque_send(tp.dev, &q))
		return;

	tp.waiting++;
	if (++tp.giving >= 2)
		tp.giving = 0;
}

bool trackpad_report(uint8_t out[8])
{
	struct tp_pad *p = &tp.pad;

	if (!tp.waiting)
		return false;

	memset(p->raw[p->cur], 0, (uint32_t)p->ctx->geo->cells * 2);
	for (uint8_t i = 0; i < p->steps; i++) {
		struct tp_answer a = { 0, i, { 0 } };

		memcpy(a.d, tp.list[tp.taking][i], 8);
		tp_decode(p, &a);
	}

	if (++tp.taking >= 2)
		tp.taking = 0;

	driver->frame(p, out);
	tp.waiting--;
	return true;
}

#endif
