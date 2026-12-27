/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

/* The 40 mm round trackpad of the VIVE Controller (2018), ported from the firmware it ships with
 * (the watchman v3 build of May 2018). */

#include "trackpad_40mm.h"
#include "trackpad.h"
#include "config.h"
#include "debug.h"
#include "factory.h"
#include "lds.h"
#include <string.h>

#pragma STDC FP_CONTRACT OFF

static const int16_t slope[6] = { -13000, -13000, -12350, -10725, -7150, -2275 };

static struct pad40 p;

static void restart(void)
{
	p.changed = 0;
	p.gathered = 0;
	p.gathering = true;
}

static void start(struct tp_pad *t, uint8_t kind)
{
	bool deep = config_int("trackpad_deep_dish", 0) != 0;

	(void)kind;
	t->wires = deep ? 2 : 1;
	t->ctx->lay->flip = 0;
	t->ctx->lay->reverse = 0;

	memset(&p, 0, sizeof p);
	p.deep = deep;
	p.z_on = (int32_t)config_int("trackpad_z_on", 1400);
	p.z_off = (int32_t)config_int("trackpad_z_off", 1200);
	p.noise = (int32_t)config_int("trackpad_noise_threshold", 0);
	p.range[0] = (int16_t)config_int("trackpad_range_xmin", 350);
	p.range[1] = (int16_t)config_int("trackpad_range_xmax", 6650);
	p.range[2] = (int16_t)config_int("trackpad_range_ymin", 700);
	p.range[3] = (int16_t)config_int("trackpad_range_ymax", 6300);

	for (int r = 0; r < 8; r++)
		for (int c = 0; c < 8; c++) {
			float dr = (float)r - 3.5f, dc = (float)c - 3.5f;
			float far = __builtin_sqrtf(dr * dr + dc * dc);

			uint16_t ring =
				(uint16_t)(int32_t)(far / 5.6f * 1300.0f);

			p.lift[r * 8 + c] = deep ? 850 : ring;
		}

	restart();
}

static void sums(const int16_t *cells)
{
	p.peak = -10000;

	for (int r = 0; r < 8; r++)
		for (int c = 0; c < 8; c++) {
			int32_t v = cells[r * 8 + c];

			if (v < 0)
				v = 0;

			p.rows[r] = c ? p.rows[r] + v : v;
			p.cols[c] = r ? p.cols[c] + v : v;

			v += p.lift[r * 8 + c];
			if (v > p.peak)
				p.peak = v;
		}
}

static int32_t middle(const int32_t *v, int32_t *at)
{
	float sum = 0, turn = 0;

	for (uint32_t i = 0; i < 8; i++) {
		turn += (float)((uint32_t)v[i] * i);
		sum += (float)v[i];
	}

	if (sum != 0)
		*at = (int32_t)((4.0f + 8.0f / 7.0f * (turn / sum - 4.0f)) *
		                1000.0f);

	return (int32_t)sum;
}

static int32_t spread(int32_t v, const int16_t *r)
{
	float f = ((float)v - (float)r[0]) / (float)(r[1] - r[0]);

	if (!(f <= 1.0f))
		f = 1.0f;
	else if (!(f >= 0))
		f = 0;

	return (int32_t)((f - 0.5f) * 2.0f * 16384.0f);
}

static float reach(int32_t x, int32_t y)
{
	return __builtin_sqrtf((float)x * (float)x + (float)y * (float)y);
}

static int32_t smooth(struct pad40_filter *f, int16_t v, float r)
{
	int32_t d = v - f->last, far = d < 0 ? -d : d, out;

	if (far > (int32_t)(500.0f + r * 700.0f)) {
		f->rate = d;
		out = v;
	} else {
		int32_t pace, shift = 10;

		f->rate += (d - f->rate) >> 3;
		pace = f->rate < 0 ? -f->rate : f->rate;

		while (pace && shift) {
			pace >>= 1;
			shift--;
		}

		out = f->last + (d >> shift);
	}

	f->last = (int16_t)out;
	return f->last;
}

static int32_t depth(int32_t x, int32_t y, int32_t z)
{
	int32_t r = (int32_t)reach(x, y), i = 4;

	if (r > 0x4000)
		r = 0x4000;
	else if (r < 0x3330)
		i = r / 0xCCC;

	if (r > (p.touched ? 0x4000 : 0x38A4))
		return -13000;

	float a = slope[i], b = slope[i + 1];
	float part = (float)(uint32_t)(r - i * 0xCCC) / 3276.0f;

	return z + (int16_t)(int32_t)(a + part * (b - a));
}

static void gather(const int16_t *cells)
{
	for (int i = 0; i < 64; i++)
		p.sum[i] = p.gathered ? p.sum[i] + cells[i] : cells[i];

	p.gathered = (p.gathered + 1) & 0xF;
	if (p.gathered)
		return;

	for (int i = 0; i < 64; i++)
		p.sum[i] /= 16;

	p.gathering = false;
}

static void settle(const int16_t *cells)
{
	for (int i = 0; i < 64; i++) {
		int16_t d = (int16_t)(cells[i] - p.sum[i]);
		int16_t far = (int16_t)(d < 0 ? -d : d);

		if (far > 42)
			p.changed++;
	}

	if (p.changed > 1) {
		restart();
		return;
	}

	p.gathered = (p.gathered + 1) & 0xF;
	if (p.gathered)
		return;

	for (int i = 0; i < 64; i++)
		p.base[i] = (int16_t)(p.base[i] + (int16_t)(p.sum[i] >> 1));

	p.gathering = true;
}

static void check(const int16_t *cells)
{
	static int16_t kept[64];

	memcpy(p.base, cells, sizeof p.base);
	if (!lds_read(0, 0, 0, kept, sizeof kept))
		return;

	for (int i = 0; i < 64; i++) {
		int32_t d = p.base[i] - kept[i];

		if (d < 0)
			d = -d;
		if (d <= 100)
			continue;

		debug_log("Trackpad: bad calibration[%d] : %d %d (%d)\n", i,
		          p.base[i], kept[i], d);
		memcpy(p.base, kept, sizeof p.base);
		return;
	}
}

static int32_t fit(int32_t v)
{
	return v > 32767 ? 32767 : v < -32768 ? -32768 : v;
}

static void frame(struct tp_pad *t, uint8_t out[8])
{
	bool noisy = p.noise && t->edge > p.noise;
	int16_t *cells = t->raw[t->cur];
	int32_t x = 0, y = 0, z, sx, sy;
	int16_t v[3];

	factory_pad(cells, 64);

	if (!noisy) {
		for (int i = 0; i < 64; i++)
			cells[i] = (int16_t)(cells[i] - p.base[i]);

		sums(cells);
	}

	sx = middle(p.rows, &x);
	sy = middle(p.cols, &y);
	x = 7000 - x;

	if (!sx || !sy || sx + sy < 0x300) {
		sx = 0;
		sy = 0;
		x = 0;
		y = 0;
	}

	z = sx + sy;
	if (z) {
		x = spread(x, &p.range[0]);
		y = spread(y, &p.range[2]);

		float r = reach(x, y) * (1.0f / 16384.0f);

		if (r > 1.0f) {
			float k = 1.0f / r;

			x = (int32_t)((float)x * k);
			y = (int32_t)((float)y * k);
			r = 1.0f;
		}

		x = smooth(&p.fx, (int16_t)x, r);
		y = smooth(&p.fy, (int16_t)y, r);
	}

	z = depth(x, y, z);

	if (p.touched ? p.peak < p.z_off : p.peak > p.z_on)
		p.touched = !p.touched;

	p.count++;

	if (z > 2000) {
		restart();
	} else if (p.gathering) {
		gather(cells);
	} else if (++p.third >= 3) {
		p.third = 0;
		settle(cells);
	}

	if (p.frames < 19 && ++p.frames == 19)
		check(cells);

	x = fit(x * 2);
	y = fit(y * 2);
	v[0] = (int16_t)(p.deep ? -y : x);
	v[1] = (int16_t)(p.deep ? -x : y);
	v[2] = (int16_t)(z / 606);
	memcpy(out, v, 6);
	out[6] = p.touched;
	out[7] = p.count;

	if (noisy)
		t->chip.h[3] = t->chip.h[3] == 8 ? 9 : 8;
}

const struct trackpad_driver trackpad_40mm = { start, frame, 0 };
