/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "trackpad.h"
#include "trackpad_measure.h"
#include "cirque.h"
#include "config.h"
#include "debug.h"
#include "factory.h"
#include "inputs.h"
#include "lds.h"
#include "spi.h"
#include "vrc.h"
#include "haptics.h"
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
static const struct tp_find tp_find8 = {
	1,     8,    8,     0,   0x9C4, 0x9C4, 0x28, 0x28, 0x12C,
	0x44C, 0xA6, 0x190, 0xA, 0,     0x341, 1,    0,    0xFFF
};
static const struct tp_find tp_find4 = {
	1,     8,    4,     0,   0x9C4, 0x9C4, 0x28, 0x28, 0x12C,
	0x44C, 0xA6, 0x190, 0xA, 0,     0x341, 1,    0,    0xFFF
};
static const struct tp_range tp_ranges[3][2] = {
	{ { 0x100, 0x800, 0, 0x7CF }, { 0x100, 0x800, 0, 0x7CF } }, /* kind 1 */
	{ { 0x16B, 0x768, 0, 0x7CF },
	  { 0x775, 0x185, 0, 0x7CF } }, /* kinds 2, 3 */
	{ { 0x1C0, 0x340, 0, 0x7CF },
	  { 0x190, 0x4C0, 0, 0x7CF } }, /* kinds 4 to 9 */
};

static struct {
	uint8_t kind;             /* the setting "trackpad" */
	uint8_t dev;              /* which of the two chips */
	volatile uint8_t waiting; /* lists sent and not yet looked at */
	uint8_t list[2][18][24];  /* sent; answers replace the first 8 bytes */
	volatile uint8_t taking;
	uint8_t giving;
	struct tp_pad pad;
	struct tp_ctx ctx;
	struct tp_filter filter[2];
	struct tp_fblock block[2];
	uint8_t filters;
	struct tp_trk trk;
	struct tp_trk_ref ref;
	struct tp_found found;
	struct tp_base base;
	struct tp_lay lay;
	struct tp_range rx, ry;
	bool started;
} tp;

/* The untouched pad as taken and as stored; the picture, raw and less the untouched pad; raw
 * answers. Outside tp, so starting again does not clear them. */
static int16_t tp_saved[64], tp_kept[64], tp_raw[64], tp_out[64], tp_stage[64];
static int32_t tp_shown;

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
	int r = 0;
	tp.pad.chip = chip;

	if (tp.kind >= 10)
		return false;
	if (tp.kind > 1) {
		tp.pad.chip.h[2] = 0xA3;
		tp.pad.chip.a = 0x92;
		r = 1;
	}

	if (tp.kind > 3) {
		small = true;
		r = 2;
	}

	tp.pad.steps = small ? 10 : 0x12;
	tp.pad.cols = 8;
	tp.pad.rows = small ? 4 : 8;
	tp.pad.raw[0] = tp_raw;
	tp.pad.out = tp_out;
	tp.pad.v40 = 0x1F4;
	tp.pad.v4c = 0x9C4;
	tp.pad.stage = tp_stage;
	tp.pad.swap = small;
	tp.pad.ctx = &tp.ctx;
	tp.pad.base = &tp.base;
	tp.pad.trk = &tp.ref;
	tp.pad.found = &tp.found;
	tp.pad.range_x = &tp.rx;
	tp.pad.range_y = &tp.ry;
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
	tp.ref.cfg = small ? &tp_find4 : &tp_find8;
	tp.ref.s = &tp.trk;
	memset(&tp.base, 0, sizeof tp.base);
	tp.base.cols = 8;
	tp.base.rows = small ? 4 : 8;
	tp.base.ref = tp_kept;
	tp.base.saved = tp_saved;
	tp.base.out = tp_out;
	tp.base.force = 1;
	tp.base.rough_limit = 5000;
	tp.base.rough_times = 50;
	tp.base.neg_on = 1;
	tp.base.neg_limit = -200;
	tp.base.neg_cells = small ? 4 : 0x40 / 3;
	tp.base.neg_times = 50;
	tp.base.skip = small ? 0xE0E0E0E0u : 0;
	tp.rx = tp_ranges[r][0];
	tp.ry = tp_ranges[r][1];
	tp.rx.from = (uint16_t)config_int("trackpad_range_xmin", tp.rx.from);
	tp.rx.to = (uint16_t)config_int("trackpad_range_xmax", tp.rx.to);
	tp.ry.from = (uint16_t)config_int("trackpad_range_ymin", tp.ry.from);
	tp.ry.to = (uint16_t)config_int("trackpad_range_ymax", tp.ry.to);
	tp.pad.swap = config_int("trackpad_swap_xy", tp.pad.swap) != 0;

	if (!lds_read(0, 0, 0, tp_kept, 0x80))
		debug_log("Trackpad: using default cal\n");

	memcpy(tp_saved, tp_kept, 0x80);
	tp_trk_reset(&tp.trk);
	tp.filters = 0xF;

	for (int i = 0; i < 2; i++) {
		tp.filter[i].on = &tp.filters;
		tp.filter[i].b = &tp.block[i];
		tp.pad.filter[i] = &tp.filter[i];
	}

	tp.started = true;
	return true;
}

void trackpad_calibrate(void)
{
	tp.pad.save = 1;
	tp.base.force = 1;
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

		tp_step_lines(tp.kind, p->ctx, i, &t);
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

static void tp_show(const char *what, const int16_t *cells)
{
	debug_time();
	debug_printf("%s", what);

	for (uint8_t r = 0; r < tp.pad.rows; r++) {
		for (uint8_t c = 0; c < tp.pad.cols; c++)
			debug_printf("%8d", cells[c + r * 8]);

		debug_printf("\n");
	}
}

bool trackpad_report(uint8_t out[8])
{
	struct tp_pad *p = &tp.pad;
	int16_t x, y;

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

	tp_process(p);
	factory_pad(p->raw[p->cur],
	            (uint32_t)((int16_t)p->rows * (int16_t)p->cols));

	if (p->show_raw && tp_shown++ > 0x14) {
		tp_shown = 0;
		tp_show("trackpad raw:\n", p->raw[p->cur]);
		tp_show("trackpad processed:\n", p->out);
	}

	x = (int16_t)(0xFFFF8000 +
	              (uint32_t)(int16_t)((int32_t)(p->finger[0].x * 0xFFFFu) /
	                                  0x7CF));
	y = (int16_t)(0xFFFF8000 +
	              (uint32_t)(int16_t)((int32_t)(p->finger[0].y * 0xFFFFu) /
	                                  0x7CF));
	memcpy(out, &x, 2);
	memcpy(out + 2, &y, 2);
	memcpy(out + 4, &p->finger[0].z, 2);
	out[6] = (uint8_t)p->finger[0].on;
	out[7] = 0;

	if (p->show_xyz && out[6])
		debug_log("Trackpad: X: %i, Y %i, Z %i\n", x, y,
		          (int16_t)p->finger[0].z);
	if (p->save && !p->base->force) {
		p->save = 0;
		lds_write(0, 0, 0, tp_saved, 0x80);
		debug_log("Trackpad: Calibration saved\n");
		memcpy(tp_kept, tp_saved, 0x80);
		vrc_song(SONG_CALIBRATED);
	}

	tp.waiting--;
	return true;
}
