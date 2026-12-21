/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "trackpad_measure.h"
#include "cirque.h"
#include "config.h"
#include "debug.h"
#include "factory.h"
#include "inputs.h"
#include "lds.h"
#include "spi.h"
#include "vrc.h"
#include <string.h>

static void tp_lines(const struct tp_ctx *c, uint32_t step, struct tp_step *t)
{
	const struct tp_geo *g = c->geo;
	if ((int32_t)(g->total / g->per - 1) < (int32_t)step)
		step = (uint16_t)(g->total / g->per - 1);
	if (g->sense <= step) {
		t->w[0] = 0xFFFFFFFF;
		t->w[1] = 0xAAAAAAAA;
		t->w[2] = 0xCCCCCCCC;
		return;
	}

	const struct tp_lay *l = c->lay;
	const struct tp_pins *p = c->pins;
	uint32_t k = l->pairs[2 * step], a = 0, b = 0,
		 j = l->pairs[2 * step + 1];
	if (l->n > k) {
		a = p->m0;
		b = (~l->pattern[k] << p->sh) & p->m0;
	}

	t->w[0] = (p->v10 << j) & p->m1;
	t->w[1] = ((p->v8 << j) & p->m1) | b;
	t->w[2] = ((p->vc << j) & p->m1) | a;
}

static uint32_t tp_wire(uint8_t kind, uint32_t w, uint32_t sh)
{
	static const uint8_t low[4] = { 0, 1, 10, 11 },
			     high[6] = { 3, 4, 5, 6, 7, 8 };
	uint32_t r = 0;

	switch (kind) {
	case 2:
		return ((w & 0xFF) << 4) | ((w >> 24) & 0xF) |
		       ((w >> 16) & 0xF000);
	case 3:
		return (w & 0xF0000000) | ((w >> 8) & 0xF0000) |
		       ((w & 0xFF) << 20);
	case 4:
	case 5:
		return ((w << 13) & 0x2000) | ((w << 11) & 0x1000) |
		       ((w << 1) & 8) | ((w >> 1) & 4) | ((w >> 14) & 0x400) |
		       ((w >> 16) & 0x200) | ((w >> 18) & 0x100) |
		       ((w >> 20) & 0x80) | ((w >> 22) & 0x40) |
		       ((w >> 24) & 0x20);
	case 6:
	case 7:
		return (w & 1) | ((w << 3) & 0x10) | ((w << 7) & 0x200) |
		       ((w << 9) & 0x1000) | ((w >> 19) & 0x20) |
		       ((w >> 23) & 4) | ((w >> 20) & 0xC0) |
		       ((w >> 18) & 0x400) | ((w >> 21) & 0x100);
	case 8:
	case 9:
		for (int i = 0; i < 4; i++)
			r |= ((w >> i) & 1) << low[i];
		for (int i = 0; i < 6; i++)
			r |= ((w >> (sh + i)) & 1) << high[i];
		return r;
	}

	return w;
}

__attribute__((noinline, used)) void tp_step_lines(uint8_t kind,
                                                   const struct tp_ctx *c,
                                                   uint32_t step,
                                                   struct tp_step *t)
{
	tp_lines(c, step, t);
	for (int i = 0; i < 3; i++) {
		uint32_t w = tp_wire(kind, t->w[i], c->pins->sh);

		if (kind == 5)
			w = (w << 16) | ((w >> 1) & 0x8000);

		t->w[i] = w;
	}
}

__attribute__((noinline, used)) void tp_apply(const struct tp_answer *a,
                                              const struct tp_lay *l)
{
	uint32_t at[2], *fixed = &at[l->by_row ? 1 : 0],
			*moving = &at[l->by_row ? 0 : 1];
	int32_t v[4];
	uint32_t j = l->pairs[2 * a->step + 1], k = l->pairs[2 * a->step];

	*fixed = j;
	if (l->flip) {
		uint32_t q = l->d / l->e;

		for (int i = 0; i < 4; i++)
			v[i] = a->d[3 - i];

		*fixed = (uint32_t)(((int32_t)(l->d - 1) % (int32_t)q) * l->e) -
		         j;
	} else
		for (int i = 0; i < 4; i++)
			v[i] = a->d[i];
	for (uint32_t n = l->halve; n; n--)
		for (int i = 0; i < 4; i++)
			v[i] /= 2;

	uint32_t pattern = l->pattern[k], end = l->n;
	int32_t way = 1;

	*moving = 0;
	if (l->reverse) {
		*moving = l->n - 1u;
		way = -1;
		end = 0xFFFFFFFF;
	}

	do {
		uint32_t stride = l->by_row ? l->n : 1;
		uint16_t *p = (uint16_t *)l->frame + l->n * at[1] + at[0];
		for (int i = 0; i < 4; i++, p += stride)
			*p = (uint16_t)(pattern & 1 ? *p - (uint32_t)v[i] :
			                              *p + (uint32_t)v[i]);

		pattern >>= 1;
		*moving += (uint32_t)way;
	} while (*moving != end);
}

__attribute__((noinline, used)) void tp_decode(struct tp_pad *p,
                                               const struct tp_answer *a)
{
	const struct tp_ctx *c = p->ctx;
	struct tp_lay *l = c->lay;

	if (a->step < c->geo->sense) {
		l->frame = p->raw[p->cur];
		tp_apply(a, l);
		l = c->lay;
		uint32_t q = l->d / l->e,
			 base = (a->step % q) * (uint32_t)(l->n * l->e) +
			        a->step / q;
		for (uint8_t k = 0; k < l->e; k++)
			p->stage[l->n * k + base] = a->d[k];
	} else if (a->step == c->geo->sense) {
		p->edge = 0;
		for (uint8_t k = 0; k < l->e; k++)
			p->edge += a->d[k];
	} else {
		for (uint8_t k = 0; k < l->e; k++)
			p->edge -= a->d[k];
		if (p->edge < 0)
			p->edge = -p->edge;

		p->edge >>= 2;
	}
}

static int32_t tp_rough(uint32_t cols, uint32_t rows, const int16_t *a,
                        const int16_t *b)
{
	int32_t sum = 0;

	for (uint32_t r = 0; r < rows; r++)
		for (uint32_t c = 0; c < cols - 1; c++) {
			int32_t d1 = a[r * cols + c] - b[r * cols + c],
				d2 = a[r * cols + c + 1] - b[r * cols + c + 1];
			d1 = (d1 < 0 ? -d1 : d1) - (d2 < 0 ? -d2 : d2);
			sum += d1 < 0 ? -d1 : d1;
		}
	for (uint32_t c = 0; c < cols; c++)
		for (uint32_t r = 0; r < rows - 1; r++) {
			int32_t d1 = a[r * cols + c] - b[r * cols + c],
				d2 = a[(r + 1) * cols + c] -
				     b[(r + 1) * cols + c];
			d1 = (d1 < 0 ? -d1 : d1) - (d2 < 0 ? -d2 : d2);
			sum += d1 < 0 ? -d1 : d1;
		}
	return sum;
}

__attribute__((noinline, used)) void tp_baseline(struct tp_base *b)
{
	bool again = false;
	uint32_t n;

	b->did = 0;
	if (b->force) {
		b->force = 0;
		again = true;
	}

	if (b->rough_on) {
		int32_t d = tp_rough(b->cols, b->rows, b->saved, b->ref) -
		            tp_rough(b->cols, b->rows, b->cur, b->ref);
		if (d > b->rough_limit) {
			if (++b->rough_count >= b->rough_times) {
				again = true;
				b->rough_count = 0;
			}
		} else
			b->rough_count = 0;
	}

	for (uint32_t k = 0;
	     (n = (uint32_t)((int16_t)b->cols * (int16_t)b->rows)) > k; k++)
		b->out[k] = (int16_t)(b->cur[k] - b->saved[k]);
	if (b->neg_on) {
		uint64_t skip = b->skip;

		b->neg_now = 0;

		for (uint32_t k = 0; k < n; k++, skip >>= 1)
			if (b->out[k] < b->neg_limit && !(skip & 1))
				b->neg_now++;
		if (b->neg_now < b->neg_cells)
			b->neg_count = 0;
		else if (++b->neg_count >= b->neg_times) {
			b->neg_count = 0;
			again = true;
		}
	}

	if (!again)
		return;

	memcpy(b->saved, b->cur,
	       (uint32_t)((int16_t)b->cols * (int16_t)b->rows) * 2);
	b->rough_count = 0;
	b->neg_count = 0;
	b->did = 1;
}

static uint32_t tp_far(int32_t a, int32_t b)
{
	uint32_t hi = (uint32_t)(a < 0 ? -a : a),
		 lo = (uint32_t)(b < 0 ? -b : b), r;
	if ((int32_t)hi < (int32_t)lo) {
		uint32_t t = hi;

		hi = lo;
		lo = t;
	}

	r = hi * 1007 + lo * 441;
	if (hi < lo << 4)
		r -= hi * 40;
	return (r + 0x200) >> 10;
}

static void tp_clear(const struct tp_find *c, struct tp_trk *s, uint32_t plane)
{
	for (uint32_t x = 0; x < c->cols; x++)
		s->mask[plane][x] = 0;
}

__attribute__((noinline)) static int32_t
tp_height(const int16_t *f, uint32_t cell, uint32_t side1, uint32_t side2)
{
	return (f[side1] + f[side2]) / 2 + f[cell];
}

__attribute__((noinline, used)) uint32_t tp_climb(const struct tp_find *c,
                                                  struct tp_trk *s, uint32_t i,
                                                  uint32_t x, uint32_t y)
{
	const uint32_t cols = c->cols, rows = c->rows;
	const int16_t *f = s->frame;
	uint32_t left = c->climbs, moved;

	do {
		moved = 0;
		for (int way = 0; way < 4; way++) { /* down, up, left, right */
			uint32_t n, lo, hi;
			if (way < 2) {
				if (way == 0 ? rows - 1 <= y : !y)
					continue;

				n = way == 0 ? y + 1 : y - 1;
				lo = x ? x - 1 : x;
				hi = cols - 1 > x ? x + 1 : x;
				if ((s->mask[0][x] & 1u << n) ||
				    tp_height(f, n * cols + x, n * cols + lo,
				              n * cols + hi) <=
				            tp_height(f, y * cols + x,
				                      y * cols + lo,
				                      y * cols + hi))
					continue;

				y = n;
			} else {
				if (way == 2 ? !x : cols - 1 <= x)
					continue;

				n = way == 2 ? x - 1 : x + 1;
				lo = y ? y - 1 : y;
				hi = rows - 1 > y ? y + 1 : y;
				if ((s->mask[0][n] & 1u << y) ||
				    tp_height(f, y * cols + n, hi * cols + n,
				              lo * cols + n) <=
				            tp_height(f, y * cols + x,
				                      hi * cols + x,
				                      lo * cols + x))
					continue;

				x = n;
			}

			moved = 1;
		}

		if (moved)
			left--;
	} while (moved && left);

	uint32_t bit = 1u << y;
	if (f[y * cols + x] < c->peak_min || (s->mask[0][x] & bit))
		return 0;

	s->cx[i] = (int8_t)x;
	s->cy[i] = (int8_t)y;

	if (c->flags & 1)
		bit |= bit << 1 | bit >> 1;
	if (c->flags & 2) {
		if (x) {
			s->mask[0][x - 1] |= bit;
			s->mask[i + 1][x - 1] |= bit;
		}

		if (c->cols - 1u > x) {
			s->mask[0][x + 1] |= bit;
			s->mask[i + 1][x + 1] |= bit;
		}
	}

	s->mask[0][x] |= bit;
	s->mask[i + 1][x] |= bit;

	return 1;
}

__attribute__((noinline, used)) void tp_grow(const struct tp_find *c,
                                             struct tp_trk *s)
{
	int32_t top = -1, under;
	const int16_t *f = s->frame;

	for (int32_t k = 0; k < c->fingers; k++) {
		if (s->state[k] < 0)
			continue;

		int32_t v = f[s->cx[k] + (int16_t)s->cy[k] * (int16_t)c->cols];
		if (v > top)
			top = v;
	}

	under = c->band + top;
	for (;;) {
		bool changed = false;
		int32_t who = -1;

		for (uint32_t x = 0; x < c->cols; x++) {
			if (s->mask[0][x] == c->full)
				continue;

			uint32_t bit = 1;
			for (uint32_t y = 0; y < c->rows; y++, bit <<= 1) {
				if (s->mask[0][x] & bit)
					continue;

				uint32_t cols = c->cols;
				int32_t v = f[y * cols + x];
				if (v <= top || v >= under)
					continue;
				for (int32_t t = 0, nf = c->fingers; t < nf;
				     t++) {
					if (++who >= nf)
						who = 0;
					if (s->state[who] < 0)
						continue;

					const uint32_t *m = s->mask[who + 1];
					bool touch = false;

					if (y && ((cols - 1 > x &&
					           (m[x + 1] & bit >> 1)) ||
					          (m[x] & bit >> 1) ||
					          (x && (m[x - 1] & bit >> 1))))
						touch = true;
					else if (c->rows - 1u > y &&
					         ((x && (m[x - 1] & bit << 1)) ||
					          (m[x] & bit << 1) ||
					          (cols - 1 > x &&
					           (m[x + 1] & bit << 1))))
						touch = true;
					else if ((x && (m[x - 1] & bit)) ||
					         (cols - 1 > x &&
					          (m[x + 1] & bit)))
						touch = true;
					if (!touch)
						continue;

					s->mask[who + 1][x] |= bit;
					s->mask[0][x] |= bit;
					changed = true;
					break;
				}
			}
		}

		if (changed)
			continue;

		top -= c->step;
		if ((int32_t)c->floor >= top)
			return;

		under -= c->step;
	}
}

__attribute__((noinline, used)) void tp_assign(const struct tp_find *c,
                                               struct tp_trk *s)
{
	const int16_t *f = s->frame;

	tp_clear(c, s, 0);
	for (uint32_t y = 0; y < c->rows; y++)
		for (uint32_t x = 0; x < c->cols; x++)
			if (f[y * c->cols + x] < (int32_t)c->floor)
				s->mask[0][x] |= 1u << y;
	for (uint32_t i = 0; i < c->fingers; i++) {
		tp_clear(c, s, (uint8_t)(i + 1));
		if (s->state[i] >= 0 &&
		    !tp_climb(c, s, i, (uint32_t)(int32_t)s->cx[i],
		              (uint32_t)(int32_t)s->cy[i]))
			s->state[i] = -1;
	}

	tp_grow(c, s);
	for (uint32_t i = 0, n = c->fingers; i < n; i++) {
		if (s->state[i] >= 0)
			continue;
		for (uint32_t y = 0; y < c->rows; y++)
			for (uint32_t x = 0; x < c->cols; x++) {
				if ((s->mask[0][x] & 1u << y) ||
				    f[y * c->cols + x] <= (int32_t)c->start ||
				    !tp_climb(c, s, i, x, y))
					continue;

				s->state[i] = 0;
				s->x[i] = (uint16_t)(((uint8_t)s->cx[i] << 8) +
				                     0x100);
				s->y[i] = (uint16_t)(((uint8_t)s->cy[i] << 8) +
				                     0x100);
				return;
			}
		return;
	}
}

__attribute__((noinline, used)) void tp_middle(const struct tp_find *c,
                                               struct tp_trk *s)
{
	static const uint8_t window[125] = {
		0xff, 0xff, 0xff, 0xff, 0xfe, 0xfe, 0xfe, 0xfd, 0xfd, 0xfc,
		0xfb, 0xfa, 0xfa, 0xf9, 0xf8, 0xf6, 0xf5, 0xf4, 0xf3, 0xf1,
		0xf0, 0xee, 0xed, 0xeb, 0xea, 0xe8, 0xe6, 0xe4, 0xe2, 0xe0,
		0xde, 0xdc, 0xda, 0xd7, 0xd5, 0xd3, 0xd0, 0xce, 0xcb, 0xc9,
		0xc6, 0xc4, 0xc1, 0xbe, 0xbc, 0xb9, 0xb6, 0xb3, 0xb0, 0xad,
		0xaa, 0xa7, 0xa5, 0xa2, 0x9e, 0x9b, 0x98, 0x95, 0x92, 0x8f,
		0x8c, 0x89, 0x86, 0x83, 0x80, 0x7c, 0x79, 0x76, 0x73, 0x70,
		0x6d, 0x6a, 0x67, 0x64, 0x61, 0x5d, 0x5a, 0x58, 0x55, 0x52,
		0x4f, 0x4c, 0x49, 0x46, 0x43, 0x41, 0x3e, 0x3b, 0x39, 0x36,
		0x34, 0x31, 0x2f, 0x2c, 0x2a, 0x28, 0x25, 0x23, 0x21, 0x1f,
		0x1d, 0x1b, 0x19, 0x17, 0x15, 0x14, 0x12, 0x11, 0x0f, 0x0e,
		0x0c, 0x0b, 0x0a, 0x09, 0x07, 0x06, 0x05, 0x05, 0x04, 0x03,
		0x02, 0x02, 0x01, 0x01, 0x01,
	};
	int32_t sum[3], sx[3], sy[3];
	uint16_t w[3];
	bool any = false;
	uint32_t nf = 0;

	for (uint8_t i = 0; (nf = c->fingers) > i; i++) {
		if (s->state[i] < 0)
			continue;

		any = true;
		int32_t v = s->x[i] > 0x480 ? (s->x[i] - 0x480) >> 8 : 0;
		s->ox[i] = (int8_t)v;

		if ((uint8_t)v > c->cols - 9)
			s->ox[i] = (int8_t)(c->cols - 9);
		if (s->ox[i] < 0)
			s->ox[i] = 0;

		v = s->y[i] > 0x480 ? (s->y[i] - 0x480) >> 8 : 0;
		s->oy[i] = (int8_t)v;

		if ((uint8_t)v > c->rows - 9)
			s->oy[i] = (int8_t)(c->rows - 9);
		if (s->oy[i] < 0)
			s->oy[i] = 0;
		for (int32_t a = 0; a < 9; a++)
			for (int32_t b = 0; b < 9; b++) {
				uint32_t d = tp_far(c->kx * (((s->ox[i] + a + 1)
				                              << 8) -
				                             s->x[i]),
				                    (((s->oy[i] + b + 1) << 8) -
				                     s->y[i]) *
				                            c->ky) >>
				             8;

				s->weight[i][a * 9 + b] = d > 0x7C ? 0 :
				                                     window[d];
			}
	}

	if (!any) {
		for (uint32_t k = 0; k < c->fingers; k++)
			s->w[k] = 0;
		return;
	}

	for (uint8_t k = 0; k < nf; k++)
		sum[k] = sx[k] = sy[k] = 0;
	for (uint32_t x = 0; x < c->cols; x++)
		for (uint32_t y = 0; y < c->rows; y++) {
			int32_t v = s->frame[y * c->cols + x];
			uint32_t all = 0;

			if (v <= 0x64)
				continue;
			for (uint8_t k = 0; k < nf; k++) {
				w[k] = 0;
				if (s->state[k] >= 0 &&
				    (uint32_t)s->ox[k] <= x &&
				    (uint32_t)(s->ox[k] + 9) > x &&
				    (uint32_t)s->oy[k] <= y &&
				    (uint32_t)(s->oy[k] + 9) > y)
					w[k] = s->weight[k]
					                [(x -
					                  (uint32_t)s->ox[k]) *
					                         9 +
					                 (y -
					                  (uint32_t)s->oy[k])];

				all += w[k];
			}

			for (uint8_t k = 0; k < nf; k++) {
				if (!w[k] || !all)
					continue;

				int32_t m = w[k] * v;
				if (w[k] < all)
					m = w[k] * (m / (int32_t)all);

				sum[k] += m;
				sx[k] += m * (int32_t)(x + 1);
				sy[k] += m * (int32_t)(y + 1);
			}
		}
	for (uint8_t k = 0; k < c->fingers; k++) {
		int32_t n = sum[k];
		if (n <= 0) {
			s->z[k] = 0;
			s->w[k] = 0;
			continue;
		}

		n += 0x3F;
		uint32_t den = (uint32_t)n >> 6,
			 px = (uint16_t)(((uint32_t)sx[k] << 2) / den),
			 py = (uint16_t)(((uint32_t)sy[k] << 2) / den);
		s->x[k] = (uint16_t)(px >= (uint32_t)c->cols << 8 ?
		                             ((uint32_t)c->cols << 8) - 1 :
		                             px);
		s->y[k] = (uint16_t)(py >= (uint32_t)c->rows << 8 ?
		                             ((uint32_t)c->rows << 8) - 1 :
		                             py);
		s->z[k] = s->w[k] =
			(uint16_t)(n >= 0x1000000 ? 0xFFFF : n >> 8);
	}
}

static void tp_track(const struct tp_find *c, struct tp_trk *s)
{
	for (uint32_t i = 0; i < c->fingers; i++)
		s->before[i] = s->state[i];

	tp_clear(c, s, 0);
	tp_assign(c, s);

	for (uint32_t n = c->passes + 1u; n; n--)
		tp_middle(c, s);
	for (uint32_t i = 0; i < c->fingers; i++) {
		if (s->state[i] < 0)
			continue;

		s->cx[i] = s->x[i] > 0x80 ? (int8_t)((s->x[i] - 0x80) >> 8) : 0;
		s->cy[i] = s->y[i] > 0x80 ? (int8_t)((s->y[i] - 0x80) >> 8) : 0;
	}

	for (uint32_t i = 0; i < c->fingers; i++)
		if (s->state[i] >= 0 && s->state[i] < 0x7F)
			s->state[i]++;
}

__attribute__((noinline, used)) void tp_locate(const struct tp_trk_ref *t,
                                               struct tp_found *out)
{
	tp_track(t->cfg, t->s);
	out->mask = 0;

	for (uint8_t i = 0; i < 2; i++) {
		const struct tp_trk *s = t->s;
		bool there = s->z[i] >= t->cfg->z_min &&
		             s->w[i] >= t->cfg->w_min;
		if (there)
			out->mask |= (uint8_t)(1u << i);

		out->f[i].x = there ? s->x[i] : 0;
		out->f[i].y = there ? s->y[i] : 0;
		out->f[i].z = there ? s->z[i] : 0;
		out->f[i].w = there ? s->w[i] : 0;
	}
}

void tp_trk_reset(struct tp_trk *s)
{
	for (int i = 0; i < 3; i++) {
		s->state[i] = -1;
		s->cx[i] = s->cy[i] = -1;
		s->x[i] = s->y[i] = s->r1e[i] = s->r24[i] = 0xFFFF;
	}
}

static const uint8_t tp_k[5] = { 3, 0, 0x10, 1, 0x10 };
static int32_t tp_calm = 0x46;

static void tp_iir(struct tp_iir *f, uint32_t v)
{
	uint32_t before = f->last,
		 d = (uint16_t)(v > before ? v - before : before - v);
	int8_t way = v > before ? 1 : -1;
	f->diff = d ? (uint16_t)d : 1;

	if (v != before) {
		if (f->dir == way || f->diff < tp_k[0]) {
			f->a++;
			f->b--;
		} else {
			f->b++;
			f->a--;
		}

		f->dir = way;
	}

	if (f->b < tp_k[1])
		f->b = (int8_t)tp_k[1];
	if (f->b > tp_k[2])
		f->b = (int8_t)tp_k[2];
	if (f->a < tp_k[3])
		f->a = (int8_t)tp_k[3];
	if (f->a > tp_k[4])
		f->a = (int8_t)tp_k[4];

	uint32_t den = (uint16_t)(f->a + f->b);
	f->out = (uint16_t)((uint32_t)(v * (uint32_t)(int32_t)f->a +
	                               (uint32_t)(int32_t)f->b * f->out) /
	                    (den ? den : 1));
	f->last = (uint16_t)v;
}

__attribute__((noinline, used)) void tp_steady(const struct tp_filter *fs,
                                               uint16_t *px, uint16_t *py,
                                               uint32_t going)
{
	struct tp_fblock *b = fs->b;
	uint32_t x = *px, y = *py, n, s;

	if (!going) {
		b->ix.last = b->ix.out = (uint16_t)x;
		b->ix.dir = 0;
		b->ix.a = b->ix.b = 1;
		b->ix.diff = 1;
		b->iy.last = b->iy.out = (uint16_t)y;
		b->iy.dir = 0;
		b->iy.a = b->iy.b = 1;
		b->iy.diff = 1;

		for (int i = 0; i < 4; i++) {
			b->med.x[i] = (uint16_t)x;
			b->med.y[i] = (uint16_t)y;
		}

		b->med.rx = b->med.ox = (uint16_t)x;
		b->med.ry = b->med.oy = (uint16_t)y;
		b->avg.at = b->avg.n = 0;

		for (int i = 0; i < 4; i++)
			b->avg.x[i] = b->avg.y[i] = 0;

		b->ad.lx = b->ad.ox = (uint16_t)x;
		b->ad.ly = b->ad.oy = (uint16_t)y;
		b->ad.rate = 10;
		return;
	}

	tp_iir(&b->ix, x);
	tp_iir(&b->iy, y);

	if (*fs->on & 1) {
		x = b->ix.out;
		y = b->iy.out;
	}

	for (int i = 0; i < 3; i++) {
		b->med.x[i] = b->med.x[i + 1];
		b->med.y[i] = b->med.y[i + 1];
	}

	b->med.x[3] = (uint16_t)x;
	b->med.y[3] = (uint16_t)y;

	for (uint32_t i = 0, best = 0xFFFF; i < 4; i++) {
		int32_t dx = b->med.rx - b->med.x[i],
			dy = b->med.ry - b->med.y[i];
		uint32_t d =
			(uint32_t)((dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy));
		if (d < best) {
			b->med.ox = b->med.x[i];
			b->med.oy = b->med.y[i];
			best = d;
		}
	}

	if (*fs->on & 2) {
		x = b->med.ox;
		y = b->med.oy;
	}

	b->avg.x[b->avg.at] = (uint16_t)x;
	b->avg.y[b->avg.at] = (uint16_t)y;

	if (++b->avg.at >= 4)
		b->avg.at = 0;
	if (b->avg.n < 4)
		b->avg.n++;

	n = b->avg.n;
	s = 0;

	for (uint32_t i = 0; i < n; i++)
		s += b->avg.x[i];

	b->avg.ox = (int16_t)((int32_t)s / (int32_t)n);
	s = 0;

	for (uint32_t i = 0; i < n; i++)
		s += b->avg.y[i];

	b->avg.oy = (int16_t)((int32_t)s / (int32_t)n);
	if (*fs->on & 4) {
		x = (uint16_t)b->avg.ox;
		y = (uint16_t)b->avg.oy;
	}

	/* quick when it moves, slow when it rests */
	int32_t dx = (int32_t)x - b->ad.lx, dy = (int32_t)y - b->ad.ly;
	int32_t move = 2 * ((dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy)) -
	               tp_calm + b->ad.rate;
	b->ad.lx = (uint16_t)x;
	b->ad.ly = (uint16_t)y;

	if (move < 0)
		b->ad.rate++;
	else if (move > 0)
		b->ad.rate = (int8_t)(b->ad.rate - 3);
	if (b->ad.rate < 2)
		b->ad.rate = 2;
	else if (b->ad.rate > 0x38)
		b->ad.rate = 0x38;

	s = (uint32_t)(b->ad.rate >> 1);
	b->ad.ox = (uint16_t)((x * (0x20 - s) + s * b->ad.ox) >> 5);
	b->ad.oy = (uint16_t)((y * (0x20 - s) + s * b->ad.oy) >> 5);

	if (*fs->on & 8) {
		x = b->ad.ox;
		y = b->ad.oy;
	}

	*px = (uint16_t)x;
	*py = (uint16_t)y;
}

__attribute__((noinline, used)) uint32_t tp_scale(const struct tp_range *r,
                                                  uint32_t v)
{
	uint32_t lo = r->from, hi = r->to;
	bool back = hi < lo;
	if (back) {
		lo = r->to;
		hi = r->from;
	}

	if (v <= lo)
		return back ? r->hi : r->lo;
	if (v >= hi)
		return back ? r->lo : r->hi;
	return (uint16_t)((back ? hi - v : v - lo) *
	                          (uint32_t)(r->hi - r->lo + 1) /
	                          (hi - lo + 1) +
	                  r->lo);
}

__attribute__((noinline, used)) void tp_process(struct tp_pad *p)
{
	struct tp_found found;

	memset(&found, 0, sizeof found);
	p->base->cur = p->raw[p->cur];
	tp_baseline(p->base);
	p->trk->s->frame = p->out;
	tp_locate(p->trk, &found);

	for (uint8_t i = 0; i < 2; i++) {
		if (!(found.mask & 1u << i)) {
			p->seen[i] = 0;
			p->finger[i].on = 0;
			continue;
		}

		if (p->seen[i] != 0xFFFFFFFF)
			p->seen[i]++;

		p->finger[i].x = (uint16_t)tp_scale(
			p->range_x, p->swap ? found.f[i].y : found.f[i].x);
		p->finger[i].y = (uint16_t)tp_scale(
			p->range_y, p->swap ? found.f[i].x : found.f[i].y);
		p->finger[i].z = p->swap ? found.f[i].w : found.f[i].z;
		p->finger[i].w = p->swap ? found.f[i].z : found.f[i].w;
		p->finger[i].on = p->seen[i] >= 4;
		tp_steady(p->filter[i], &p->finger[i].x, &p->finger[i].y,
		          p->seen[i] >= 4);
	}

	memcpy(p->found, &found, 0x12);
}
