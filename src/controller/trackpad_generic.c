/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

/* Finds fingers on the pad and follows them, as Valve's firmware has done since late 2018. */

#include "trackpad.h"
#include "trackpad_measure.h"
#include "config.h"
#include "debug.h"
#include "factory.h"
#include "lds.h"
#include "vrc.h"
#include "haptics.h"
#include <string.h>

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
	struct tp_filter filter[2];
	struct tp_fblock block[2];
	uint8_t filters;
	struct tp_trk trk;
	struct tp_trk_ref ref;
	struct tp_found found;
	struct tp_base base;
	struct tp_range rx, ry;
} tg;

/* The untouched pad as taken and as stored, and the picture less the untouched pad. Outside tg,
 * so starting again does not clear them. */
static int16_t tp_saved[64], tp_kept[64], tp_out[64];
static int32_t tp_shown;

static void start(struct tp_pad *p, uint8_t kind)
{
	bool small = p->rows == 4;
	int r = kind > 3 ? 2 : kind > 1 ? 1 : 0;

	memset(&tg, 0, sizeof tg);
	p->out = tp_out;
	p->v40 = 0x1F4;
	p->v4c = 0x9C4;
	p->swap = small;
	p->base = &tg.base;
	p->trk = &tg.ref;
	p->found = &tg.found;
	p->range_x = &tg.rx;
	p->range_y = &tg.ry;
	tg.ref.cfg = small ? &tp_find4 : &tp_find8;
	tg.ref.s = &tg.trk;
	tg.base.cols = 8;
	tg.base.rows = small ? 4 : 8;
	tg.base.ref = tp_kept;
	tg.base.saved = tp_saved;
	tg.base.out = tp_out;
	tg.base.force = 1;
	tg.base.rough_limit = 5000;
	tg.base.rough_times = 50;
	tg.base.neg_on = 1;
	tg.base.neg_limit = -200;
	tg.base.neg_cells = small ? 4 : 0x40 / 3;
	tg.base.neg_times = 50;
	tg.base.skip = small ? 0xE0E0E0E0u : 0;
	tg.rx = tp_ranges[r][0];
	tg.ry = tp_ranges[r][1];
	tg.rx.from = (uint16_t)config_int("trackpad_range_xmin", tg.rx.from);
	tg.rx.to = (uint16_t)config_int("trackpad_range_xmax", tg.rx.to);
	tg.ry.from = (uint16_t)config_int("trackpad_range_ymin", tg.ry.from);
	tg.ry.to = (uint16_t)config_int("trackpad_range_ymax", tg.ry.to);
	p->swap = config_int("trackpad_swap_xy", p->swap) != 0;

	if (!lds_read(0, 0, 0, tp_kept, 0x80))
		debug_log("Trackpad: using default cal\n");

	memcpy(tp_saved, tp_kept, 0x80);
	tp_trk_reset(&tg.trk);
	tg.filters = 0xF;

	for (int i = 0; i < 2; i++) {
		tg.filter[i].on = &tg.filters;
		tg.filter[i].b = &tg.block[i];
		p->filter[i] = &tg.filter[i];
	}
}

static void tp_show(const struct tp_pad *p, const char *what,
                    const int16_t *cells)
{
	debug_time();
	debug_printf("%s", what);

	for (uint8_t r = 0; r < p->rows; r++) {
		for (uint8_t c = 0; c < p->cols; c++)
			debug_printf("%8d", cells[c + r * 8]);

		debug_printf("\n");
	}
}

static void frame(struct tp_pad *p, uint8_t out[8])
{
	int16_t x, y;

	tp_process(p);
	factory_pad(p->raw[p->cur],
	            (uint32_t)((int16_t)p->rows * (int16_t)p->cols));

	if (p->show_raw && tp_shown++ > 0x14) {
		tp_shown = 0;
		tp_show(p, "trackpad raw:\n", p->raw[p->cur]);
		tp_show(p, "trackpad processed:\n", p->out);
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
}

static void calibrate(struct tp_pad *p)
{
	p->save = 1;
	tg.base.force = 1;
}

const struct trackpad_driver trackpad_generic = { start, frame, calibrate };
