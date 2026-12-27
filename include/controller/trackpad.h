/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef TRACKPAD_H
#define TRACKPAD_H

#include "board_def.h"
#include "common.h"

/* how many measurements, and cells */
struct tp_geo {
	uint8_t a, b, per, pad;
	uint16_t total, sense, cells;
};

/* the chip's pins for the lines */
struct tp_pins {
	uint32_t m0, m1, v8, vc, v10;
	uint8_t sh, x15, x16, x17;
};

/* how the lines lie on the pad */
struct tp_lay {
	uint8_t by_row, halve, flip, reverse;
	const uint32_t *pattern;
	const uint8_t *pairs;
	uint8_t n, d, e, f;
	int16_t *frame;
};

struct tp_ctx {
	const struct tp_geo *geo;
	const struct tp_pins *pins;
	struct tp_lay *lay;
};

struct tp_step {
	uint8_t a, b;
	uint32_t w[3];
};

struct tp_answer {
	uint32_t x, step;
	int16_t d[4];
};

/* the untouched pad */
struct tp_base {
	uint8_t cols, rows;
	int16_t *ref, *saved, *cur, *out;
	uint8_t force, did, rough_on;
	int32_t rough_limit;
	uint32_t rough_times, rough_count;
	uint8_t neg_on;
	int32_t neg_limit;
	uint32_t neg_cells, neg_times, neg_now, neg_count;
	uint64_t skip;
};

/* how fingers are looked for */
struct tp_find {
	uint8_t fingers, cols, rows, x3;
	uint16_t z_min, w_min;
	uint8_t kx, ky;
	uint16_t floor, start, step, band;
	uint8_t climbs, x13;
	uint16_t peak_min;
	uint8_t passes, flags;
	uint32_t full;
};

/* the fingers */
struct tp_trk {
	int8_t state[3], before[3];
	int16_t cx[3], cy[3];
	uint16_t x[3], y[3], r1e[3], r24[3], z[3], w[3];
	uint32_t mask[4][40]; /* bits per cell, [0] not free, [1..3] a finger */
	uint8_t weight[3][81];
	int8_t ox[3], oy[3];
	int16_t *frame;
};

struct tp_trk_ref {
	const struct tp_find *cfg;
	struct tp_trk *s;
};

struct tp_found {
	uint8_t mask;

	struct {
		uint16_t x, y, z, w;
	} f[2];
};

struct tp_iir {
	uint16_t last;
	int8_t dir, a, b;
	uint8_t pad;
	uint16_t out, diff;
};

struct tp_fblock {
	struct tp_iir ix, iy;

	struct {
		uint16_t x[4], y[4], rx, ry, ox, oy;
	} med;

	struct {
		uint16_t at, n, x[4], y[4];
		int16_t ox, oy;
	} avg;

	struct {
		int8_t rate;
		uint16_t lx, ly, ox, oy;
	} ad;
};

struct tp_filter {
	const uint8_t *on;
	struct tp_fblock *b;
};

struct tp_range {
	uint16_t from, to, lo, hi;
};

/* what a measurement tells the chip */
struct tp_chip {
	uint8_t h[4];
	uint16_t h4, h6;
	uint8_t a, b;
	uint32_t w0, w2, w1;
	uint8_t last;
};

struct tp_pad {
	struct tp_chip chip;
	void *map1, *map2; /* unused */
	struct tp_ctx *ctx;
	uint8_t steps;
	struct tp_base *base;
	uint8_t cols, rows, cur;
	int16_t *raw[1], *out;
	int32_t edge;
	uint32_t v40;
	struct tp_trk_ref *trk;
	struct tp_found *found;
	uint32_t v4c;
	uint32_t seen[2];

	struct {
		uint32_t on;
		uint16_t x, y, z, w;
	} finger[2];
	struct tp_filter *filter[2];
	const struct tp_range *range_x, *range_y;
	uint8_t swap;
	int16_t *stage;
	uint8_t show_xyz, show_raw, save;
	uint8_t wires; /* how the pad's lines reach the chip */
};

/* what makes a report of the picture */
struct trackpad_driver {
	void (*start)(struct tp_pad *p, uint8_t kind);
	void (*frame)(struct tp_pad *p, uint8_t out[8]);
	void (*calibrate)(
		struct tp_pad *p); /* take the untouched pad again and store it */
};

extern const struct trackpad_driver trackpad_generic, trackpad_40mm;

#ifdef BOARD_TRACKPAD
bool trackpad_start(void);
void trackpad_tick(void);
bool trackpad_report(uint8_t out[8]);
void trackpad_calibrate(void);
void trackpad_command(const char *what);
#else
static inline bool trackpad_start(void)
{
	return false;
}

static inline void trackpad_tick(void)
{
}

static inline bool trackpad_report(uint8_t out[8])
{
	(void)out;
	return false;
}

static inline void trackpad_calibrate(void)
{
}

static inline void trackpad_command(const char *what)
{
	(void)what;
}
#endif

#endif
