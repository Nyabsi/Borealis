/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "sob.h"
#include "sob_task.h"
#include "sob_search_task.h"
#include "sob_codes.h"
#include "utils.h"
#include "fault.h"
#include "config.h"
#include "debug.h"
#include "fpga_time.h"
#include "lep.h"
#include "light_watch.h"
#include "schedule_beams.h"
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "sob_types.h"

#define RING(i) ((i) & 0x7F)

/* a base station's flags */
enum {
	B_NEW_HITS = 0x80,
	B_TIMED = 0x40,    /* its turn */
	B_OLD_HITS = 0x20, /* from the turn before */
	B_SLOW = 0x02
};

/* a pulse's flags */
enum {
	P_REACHES_END = 0x01,
	P_BAD = 0x02,
	P_SECOND_CODE = 0x04,
	P_CROWDED = 0x08, /* not alone on its sensor */
	P_TIMED = 0x10,
	P_TWO_ANSWERS = 0x20,
	P_NO_BASE = 0x80
};

/* what is counted */
enum {
	S_PULSES,
	S_PULSES_DROPPED,
	S_HITS,
	S_HITS_DROPPED,
	S_HITS_MATCHED,
	S_HITS_UNFIT_START,
	S_HITS_UNFIT_END,
	S_HITS_UNUSED,
	S_COMPARED,
	S_ONLY_END,
	S_NO_END,
	S_NO_BASE,
	S_FEW_BITS,
	S_TWO_BASES,
	S_TWO_CODES,
	S_CROWDED,
	S_FAR_OFF,
	S_DISAGREED,
	S_ENDS_UNALIGNED,
	S_END_MISMATCH,
	S_FEW_END_BITS,
	S_COUNT
};

/* notifications */
enum {
	NOTE_RESET = 1,
	NOTE_READY = 2, /* the background task is */
	NOTE_SEARCH = 1 /* to the background task */
};

#define BASES 4
#define LOCKED 15    /* turns in a row until a base station is trusted */
#define BITS_LEAST 8 /* to tell where in the code they are */

static struct {
	struct base base[BASES];
	int64_t next_due, search_after;
	volatile uint8_t searching, resetting;
	uint8_t tried, pad1;
	uint32_t search_tick;
	int64_t search_time;
	struct search search;
	uint32_t pad2;
	struct extra extra[3];
	int32_t found_pos, found_n, found_bits, pad3;
	struct pulse pulse[128];
	volatile uint32_t out, mid, in;
	uint32_t pad4;
	struct hit hit[128];
	volatile uint32_t hit_out, hit_in;
	uint16_t slow;
	uint8_t order[16], pad5[10], raw, pad6[3];
	uint32_t stat[S_COUNT];
	uint32_t rate_tick;
	volatile uint16_t lost, dark;
	float lost_rate, dark_rate;

	const int32_t (*near)[2], (*far)[2];
} sob;

static TaskHandle_t task, background;

static int32_t nearest(float x)
{
	float r;
	int32_t i;

	__asm("vcvtr.s32.f32 %0, %1" : "=t"(r) : "t"(x));
	memcpy(&i, &r, 4);
	return i;
}

static float settle(uint32_t n)
{
	static const uint32_t t[50] = {
		0x3F800000, 0x3F666666, 0x3F4F5C28, 0x3F3A9FBE, 0x3F27F62A,
		0x3F172A59, 0x3F080C83, 0x3EF4E352, 0x3EDC6630, 0x3EC65BF7,
		0x3EB285F8, 0x3EA0ABC5, 0x3E909A98, 0x3E8224BB, 0x3E6A421E,
		0x3E52D51A, 0x3E3DBFCB, 0x3E2AC636, 0x3E19B264, 0x3E0A53C0,
		0x3DF8FD26, 0x3DE01708, 0x3DC9AE54, 0x3DB5834B, 0x3DA35C90,
		0x3D930681, 0x3D8452A7, 0x3D6E2E60, 0x3D565CF0, 0x3D40ED3E,
		0x3D2DA251, 0x3D1C4548, 0x3D0CA4C1, 0x3CFD288E, 0x3CE3D7B3,
		0x3CCD0EED, 0x3CB88D6F, 0x3CA618E3, 0x3C957CCC, 0x3C8689EB,
		0x3C722B73, 0x3C59F3E8, 0x3C442850, 0x3C308AAE, 0x3C1EE336,
		0x3C0EFFB0, 0x3C00B2EB, 0x3BE7A874, 0x3BD07E02, 0x3BBBA49B,
	};
	float f;
	memcpy(&f, &t[n], 4);
	return f;
}

void sob_hit(uint64_t time, uint32_t data, uint32_t mask, uint8_t sensor,
             uint8_t end)
{
	uint32_t i = sob.hit_in, n = RING(i + 1);

	sob.stat[S_HITS]++;

	if (sob.hit_out == n) {
		sob.stat[S_HITS_DROPPED]++;
		return;
	}

	struct hit *h = &sob.hit[i];
	h->time = time;
	h->data = data;
	h->mask = mask;
	h->sensor = sensor;
	h->end = end;
	sob.hit_in = n;
}

void sob_pulse(uint64_t time, uint32_t width, uint8_t sensor, uint8_t kind)
{
	if (width > 8000)
		return;

	uint32_t i = sob.in, n = RING(i + 1);
	sob.stat[S_PULSES]++;

	if (sob.out == n) {
		sob.stat[S_PULSES_DROPPED]++;
		return;
	}

	struct pulse *p = &sob.pulse[i];
	p->flags = 0;
	p->sensor = sensor;
	p->time = time;
	p->width = width;
	p->kind = kind;
	p->a_mask = p->b_mask = 0;
	p->base = -1;
	sob.in = n;
}

static bool fails(const int32_t f[3][2], int32_t width, uint32_t ticks)
{
	int32_t x = (int32_t)(ticks << 16);
	return f[0][0] * width + f[0][1] > x || f[1][0] * width + f[1][1] > x ||
	       f[2][0] * width + f[2][1] > x;
}

static void __attribute__((noinline)) match(int64_t now)
{
	int64_t too_old = INT64_MIN;
	uint32_t h = sob.hit_out, first = sob.mid, in = sob.in;

	if (h == sob.hit_in)
		return;
	if (first == in) {
		if (sob.out != first)
			now = sob.pulse[RING(first + 127)].time - 8000;

		too_old = now - 240;
		goto tidy;
	}

	const struct pulse *newest = &sob.pulse[RING(in + 127)];
	int64_t last = newest->time + newest->width + 16, before = INT64_MAX,
		p_end = 0;
	too_old = last - 8240;
	uint32_t cur = 0xFFFFFFFF;
	struct pulse *p = 0;

	for (; h != sob.hit_in; h = RING(h + 1)) {
		struct hit *x = &sob.hit[h];
		if (!x->mask)
			continue;
		if (last < x->time)
			break;

		int64_t from = x->time + __CLZ(x->mask) * 8,
			to = x->time + (32 - __builtin_ctz(x->mask)) * 8;
		if (before >= from && sob.mid != cur) {
			while (first != in &&
			       sob.pulse[first].time + sob.pulse[first].width <
			               x->time)
				first = RING(first + 1);
			if (first == in)
				break;

			cur = first;
			before = INT64_MIN;
			p = &sob.pulse[cur];
			p_end = p->time + p->width;
		}

		for (;;) {
			sob.stat[S_COMPARED]++;
			if (to < p_end - 8000)
				break;
			if (to >= p->time - 150 && x->sensor == p->sensor &&
			    p_end >= from) {
				if (x->end) {
					if (fails(sob.far, p->width,
					          (uint32_t)to -
					                  (uint32_t)p_end))
						sob.stat[S_HITS_UNFIT_END]++;
					else {
						p->b_time = x->time;
						p->b_data = x->data;
						p->b_mask = x->mask;
						sob.stat[S_HITS_MATCHED]++;
					}
				} else if (p->a_mask ||
				           fails(sob.near, p->width,
				                 (uint32_t)p->time -
				                         (uint32_t)from))
					sob.stat[S_HITS_UNFIT_START]++;
				else {
					p->a_time = x->time;
					p->a_data = x->data;
					p->a_mask = x->mask;

					if (!fails(sob.far, p->width,
					           (uint32_t)to -
					                   (uint32_t)p_end))
						p->flags |= P_REACHES_END;

					sob.stat[S_HITS_MATCHED]++;
				}

				x->mask = 0;
				break;
			}

			uint32_t next = RING(cur + 1);
			if (next == in)
				break;

			before = p_end;
			cur = next;
			p = &sob.pulse[cur];
			p_end = p->time + p->width;
		}
	}
tidy:
	for (h = sob.hit_out; h != sob.hit_in; sob.hit_out = h = RING(h + 1)) {
		if (!sob.hit[h].mask)
			continue;
		if (too_old < sob.hit[h].time)
			return;

		sob.stat[S_HITS_UNUSED]++;
	}
}

static int32_t order(uint8_t a, uint8_t b)
{
	return sob.pulse[a].phase - sob.pulse[b].phase;
}

static void swap(uint8_t *a, uint8_t *b)
{
	uint8_t t = *a;

	*a = *b;
	*b = t;
}

static void sort(uint8_t *v, int32_t n)
{
	if (n > 10) {
		struct {
			uint8_t *v;
			int32_t n;
		} stack[32];

		int depth = 0;
		uint8_t *a = v;
		int32_t m = n;

		for (;;) {
			uint8_t *mid = a + m / 2, *high = a + m - 1;
			if (order(*a, *mid) > 0)
				swap(a, mid);
			if (order(*mid, *high) > 0) {
				if (order(*a, *high) > 0)
					swap(a, high);

				swap(mid, high);
			}

			uint8_t *pivot = high - 1, *i = a, *j = pivot;
			swap(mid, pivot);

			for (;;) {
				do
					i++;
				while (order(*i, *pivot) < 0);
				do
					j--;
				while (order(*j, *pivot) > 0);
				if (j <= i)
					break;

				swap(i, j);
			}

			swap(i, pivot);
			int32_t left = i - a - 1, right = m - left - 1;
			if (left > right) {
				if (right > 10) {
					stack[depth].v = a;
					stack[depth++].n = left;
					a = i;
					m = right;
					continue;
				}

				if (left > 10) {
					m = left;
					continue;
				}
			} else {
				if (left > 10) {
					stack[depth].v = i;
					stack[depth++].n = right;
					m = left;
					continue;
				}

				if (right > 10) {
					a = i;
					m = right;
					continue;
				}
			}

			if (!depth)
				break;

			a = stack[--depth].v;
			m = stack[depth].n;
		}
	}

	for (int32_t k = 1; k < n; k++) {
		uint8_t x = v[k];
		int32_t j = k - 1;
		for (; j >= 0 && order(v[j], x) > 0; j--)
			v[j + 1] = v[j];

		v[j + 1] = x;
	}
}

static int32_t distance(int32_t a, int32_t b)
{
	return a > b ? a - b : b - a;
}

static void __attribute__((noinline)) solve(int b)
{
	struct base *s = &sob.base[b];
	uint8_t list[128], sorted[128];
	int32_t n = 0, around = 2, phase;
	struct pulse *best = 0;
	int32_t sync = 0;
	bool bad = false;

	if (!s->channel || !(s->flags & B_NEW_HITS))
		return;

	s->flags &= ~B_NEW_HITS;
	for (uint32_t i = sob.out; i != sob.mid; i = RING(i + 1)) {
		struct pulse *p = &sob.pulse[i];
		if (p->base != b || (p->flags & P_TIMED))
			continue;
		if (p->pos < 0x340) {
			s->flags |= B_OLD_HITS;
			p->base = -1;
		} else
			list[n++] = i;
	}

	if (!n)
		return;
	if (!(s->flags & B_TIMED) || s->locked < LOCKED) {
		memcpy(sorted, list, n);
		sort(sorted, n);
		best = &sob.pulse[sorted[n / 2]];
	}

	if (s->locked < LOCKED)
		around = (int32_t)((uint32_t)sob.pulse[list[n - 1]].time -
		                   (uint32_t)sob.pulse[list[0]].time) /
		                 10000 +
		         2;

	phase = best ? best->phase : s->phase;

	if (!(s->flags & B_TIMED)) {
		int32_t agree = 0;

		for (int32_t i = 0; i < n; i++)
			agree += distance(phase, sob.pulse[list[i]].phase) <=
			         around;
		if (agree < 2) {
			sob.stat[S_DISAGREED]++;
			bad = true;
		} else {
			s->phase = phase;
			int64_t t = best->ref -
			            nearest((float)(best->pos * 8) * s->rate);
			int32_t took = (int32_t)((uint32_t)t -
			                         (uint32_t)s->sync),
				period = s->channel->period;
			if (took > period - 500 && took < period + 500) {
				float gain = 0.03f;

				if ((int32_t)s->locked < 50)
					gain += 0.97f * settle(s->locked);

				s->period_error += ((float)(took - period) -
				                    s->period_error) *
				                   gain;
				s->period = s->period_error + (float)period;
			}

			sync = (int32_t)((uint32_t)t + 0x34);
			s->sync = t;
			s->flags |= B_TIMED;
		}
	}

	for (int32_t i = 0; i < n; i++) {
		struct pulse *p = &sob.pulse[list[i]];

		if (bad) {
			p->base = -1;
			continue;
		}

		if (distance(phase, p->phase) > around) {
			p->base = -1;
			sob.stat[S_FAR_OFF]++;
			continue;
		}

		p->sync = sync;
		sync = 0;

		if (!s->first_pos) {
			s->first_pos = p->pos;
			s->first_time = p->ref;
		}

		s->last_pos = p->pos;
		s->last_time = p->ref;
		p->flags |= P_TIMED;
		s->hits++;
		s->total++;
	}
}

static void forget(int b)
{
	if (!sob.base[b].channel)
		return;
	for (uint32_t i = sob.out; i != sob.mid; i = RING(i + 1))
		if (sob.pulse[i].base == b)
			sob.pulse[i].base = -1;

	sob.base[b].channel = 0;
	schedule_beams_forget(b);
}

static void __attribute__((noinline)) turns(int64_t now)
{
	if (now < sob.next_due)
		return;
	do {
		int64_t soonest = INT64_MAX;

		for (int b = 0; b < BASES; b++) {
			struct base *s = &sob.base[b];
			if (!s->channel)
				continue;
			if (now >= s->due) {
				solve(b);
				if (s->sync + (s->locked < LOCKED ?
				                       FPGA_SECOND :
				                       10 * FPGA_SECOND) <
				    now) {
					forget(b);
					continue;
				}

				int32_t n = s->last_pos - s->first_pos,
					took = (int32_t)((uint32_t)s->last_time -
					                 (uint32_t)
					                         s->first_time);
				bool better = false;

				if (n > 10000 && s->channel->period > took) {
					float expected = (float)(n * 8),
					      off = ((float)took - expected) /
					            expected;

					if (off > -0.0002f && off < 0.0002f) {
						float gain = 0.01f;

						if ((int32_t)s->locked < 50)
							gain += 0.99f *
							        settle(s->locked);

						s->rate_error +=
							(off - s->rate_error) *
							0.4f * gain;
						s->rate = s->rate_error + 1.0f;
						better = true;
					}
				}

				if ((s->flags & B_TIMED) &&
				    (better || s->locked > LOCKED))
					s->locked++;

				float change = (float)s->hits - s->hit_rate;
				s->hit_rate +=
					(change < 0 ? 0.01f : 0.25f) * change;
				s->hits = 0;
				s->flags &= ~(B_TIMED | B_OLD_HITS);
				s->first_pos = s->last_pos = 0;
				s->first_time = s->last_time = 0;
				int64_t next = s->sync + nearest(s->period);
				if (next > s->due)
					s->next = next;
				else
					s->next += nearest(s->period);

				s->due =
					s->next + (uint32_t)(s->period * 0.95f);
			}

			if (s->due <= soonest)
				soonest = s->due;
		}

		sob.next_due = soonest;
	} while (now >= sob.next_due);
}

static void identify(struct pulse *p, int64_t end)
{
	bool both = false;
	uint32_t data, mask, data2 = 0, mask2 = 0;
	int32_t offset, delta = 0;

	if (!p->a_mask) {
		if (p->b_mask)
			sob.stat[S_ONLY_END]++;
		else
			sob.dark++;
		return;
	}

	if (!p->b_mask && !(p->flags & P_REACHES_END))
		sob.stat[S_NO_END]++;

	turns(end);
	if (!(p->flags & P_REACHES_END)) {
		if (!p->b_mask) {
			p->flags |= P_BAD;
			return;
		}

		uint8_t d = (uint32_t)p->a_time & 0xFF,
			e = (uint32_t)p->b_time & 0xFF, x = (d - e) & 7,
			y = (e - d) & 7;
		if ((x < y ? x : y) > 1) {
			p->flags |= P_BAD;
			sob.stat[S_ENDS_UNALIGNED]++;
			return;
		}

		both = true;
	}

	int64_t t = p->a_time;
	data = p->a_data;
	mask = p->a_mask;
	if (code_longest(&data, &mask, &offset) < BITS_LEAST) {
		sob.stat[S_FEW_BITS]++;
		return;
	}

	t += offset;
	if (both) {
		int64_t t2 = p->b_time + __CLZ(p->b_mask) * 8;
		int z = __builtin_ctz(p->b_mask);

		mask2 = p->b_mask >> z;
		data2 = p->b_data >> z;

		if (__builtin_popcount(mask2) < BITS_LEAST) {
			sob.stat[S_FEW_END_BITS]++;
			p->flags |= P_BAD;
			return;
		}

		delta = (int32_t)((t2 - t + 4) / 8);
	}

	for (int b = 0; b < BASES; b++) {
		struct base *s = &sob.base[b];
		int32_t around = 8, shift = 0, which = -1, value = NOTHING;

		if (!s->channel || s->due < t)
			continue;

		int32_t here = (int32_t)((float)(t - s->next) / s->rate);
		if (here < 0)
			continue;
		if (s->locked < LOCKED) {
			around = (int32_t)((uint32_t)t - (uint32_t)s->sync) /
			                 80000 +
			         8;
			if (around >= 750)
				around = 750;
		} else if (s->flags & B_TIMED) {
			around = 2;
			shift = s->phase;
		}

		int32_t place = (here + shift + 4) / 8;
		for (int k = 0; k < 2; k++) {
			int32_t r = code_find_near(s->channel->code[k], place,
			                           data, mask, around, 0);
			if (r == NOTHING)
				continue;
			if (which >= 0) {
				p->flags |= P_TWO_ANSWERS;
				sob.stat[S_TWO_CODES]++;
				return;
			}

			which = k;
			value = r;
		}

		if (which < 0)
			continue;

		int32_t pos = place + value, phase = pos * 8 - here;
		if (p->base != -1) {
			p->flags |= P_TWO_ANSWERS;
			p->base = -1;
			p->pos = -1;
			sob.stat[S_TWO_BASES]++;
			return;
		}

		if (both && code_find_near(s->channel->code[which], pos + delta,
		                           data2, mask2, 1, 1)) {
			p->flags |= P_BAD;
			sob.stat[S_END_MISMATCH]++;
			return;
		}

		p->base = b;
		p->pos = pos;
		p->ref = t;

		if (which)
			p->flags |= P_SECOND_CODE;

		p->phase = phase < -32768 ? -32768 :
		           phase > 32767  ? 32767 :
		                            phase;
	}

	if (p->base == -1) {
		p->flags |= P_NO_BASE;
		sob.stat[S_NO_BASE]++;
		sob.lost++;
		light_watch_seen(false);
		schedule_beams_stray();
	} else {
		struct base *s = &sob.base[p->base];

		s->flags |= B_NEW_HITS;
		light_watch_seen(true);
		schedule_beams_flash(p->base, p->sensor, p->time + p->width / 2,
		                     (uint32_t)nearest(s->period));
	}
}

static void __attribute__((noinline)) sort_out(int64_t now)
{
	while (sob.mid != sob.in) {
		struct pulse *p = &sob.pulse[sob.mid];
		int64_t end = p->time + p->width;
		if (now < end)
			break;

		identify(p, end);
		sob.mid = RING(sob.mid + 1);
	}

	turns(now - 8000);
}

static bool __attribute__((noinline)) look_for_new(int64_t now)
{
	const struct pulse *found[4];

	struct {
		int64_t time;
		uint32_t data;
		int32_t n;
	} c[4];

	int n = 0, best = -1, j = 0;
	int32_t bits = 0, offset;
	int64_t taken_to = 0;

	if (sob.searching || now < sob.search_after || sob.lost_rate < 150.0f)
		return false;

	uint32_t i = sob.out, mid = sob.mid;
	if (i == mid || now - 2 * FPGA_MS < sob.pulse[i].time)
		return false;
	for (; i != mid; i = RING(i + 1)) {
		const struct pulse *p = &sob.pulse[i];
		int lead = p->a_mask ? __CLZ(p->a_mask) : 32,
		    trail = p->a_mask ? __builtin_ctz(p->a_mask) : 32;

		if (n) {
			if (found[0]->a_time + 2 * FPGA_MS < p->a_time)
				break;
			if (p->a_time + lead * 8 < taken_to)
				continue;
		}

		if (!(p->flags & P_NO_BASE) || p->base != -1 || !p->a_mask)
			continue;

		taken_to = p->a_time + (32 - trail) * 8;
		found[n++] = p;

		if (n == 4)
			break;
	}

	if (n < 2)
		return false;
	for (int k = 0; k < n; k++) {
		uint32_t mask = found[k]->a_mask;

		c[k].data = found[k]->a_data;
		c[k].n = code_longest(&c[k].data, &mask, &offset);
		c[k].time = found[k]->a_time + offset;

		if (c[k].n < BITS_LEAST)
			c[k].n = 0;
		if (c[k].n > bits && (found[k]->a_data & found[k]->a_mask)) {
			bits = c[k].n;
			best = k;
		}
	}

	if (best < 0)
		return false;

	memset((uint8_t *)&sob + 0x170, 0, 0x288);
	for (int k = 0; k < n && j < 3; k++) {
		if (k == best)
			continue;

		struct extra *x = &sob.extra[j];
		x->time = found[k]->a_time;
		x->data = found[k]->a_data;
		x->mask = found[k]->a_mask;
		x->n = code_longest(&x->data, &x->mask, &offset);
		x->time += offset;
		x->errors = 0;

		if (x->n < BITS_LEAST) {
			x->n = 0;
			continue;
		}

		int32_t places = (int32_t)((x->time - c[best].time + 4) / 8);
		/* only the low half */
		memcpy(&x->time, &places, 4);
		j++;
		bits += x->n;
	}

	if (bits < 32)
		return false;

	sob.tried = 0;
	sob.search_time = c[best].time;
	code_search_begin(&sob.search, sob_channels[sob.order[0]].code[0],
	                  c[best].data, c[best].n);
	sob.search_tick = xTaskGetTickCount();
	sob.searching = 1;
	sob.search_after = now + 1001 * FPGA_MS;

	return true;
}

static void __attribute__((noinline)) report(int64_t now)
{
	int64_t until = now - 2 * FPGA_MS;

	for (; sob.out != sob.mid; sob.out = RING(sob.out + 1)) {
		struct pulse *p = &sob.pulse[sob.out];
		if (until < p->time)
			return;
		if (p->base != -1 && !(p->flags & P_TIMED))
			solve(p->base);
		if (p->base == -1) {
			if (!sob.raw)
				continue;

			int which = -1; /* the one whose turn began last */
			int64_t latest = INT64_MIN;

			for (int b = 0; b < BASES; b++)
				if (sob.base[b].channel &&
				    sob.base[b].sync >= latest) {
					which = b;
					latest = sob.base[b].sync;
				}
			if (which < 0)
				continue;

			p->base = which;
			p->sync = 0;
			p->flags |= P_TIMED;
		}

		if (!(p->flags & P_TIMED))
			continue;

		struct base *s = &sob.base[p->base];
		uint8_t channel = s->channel->name[0];
		bool slow = s->flags & B_SLOW;

		if (p->sync)
			lep_found((uint32_t)p->sync,
			          (p->flags & P_SECOND_CODE) != 0, slow,
			          p->sensor, channel, true);
		if (s->locked < LOCKED || (p->flags & P_CROWDED))
			continue;

		lep_found(p->time, p->width, slow, p->sensor, channel, false);
	}
}

static void wipe(void)
{
	sob.resetting = 1;
	memset(sob.base, 0, sizeof sob.base);
	memset(sob.pulse, 0, 0x2010); /* and out, mid, in */
	memset(sob.hit, 0, 0xC08);
	memset(sob.stat, 0, sizeof sob.stat);
	sob.rate_tick = 0;
	sob.lost = sob.dark = 0;
	sob.lost_rate = sob.dark_rate = 0;
	sob.next_due = sob.search_after = 0;
}

static void __attribute__((noinline)) mark_crowds(void)
{
	uint8_t count[32] = { 0 };
	uint32_t from = sob.out;

	for (uint32_t i = sob.out; i != sob.in; i = RING(i + 1)) {
		struct pulse *p = &sob.pulse[i];
		if (count[p->sensor & 31]) {
			for (; from != i &&
			       sob.pulse[from].time + sob.pulse[from].width <
			               p->time - 8000;
			     from = RING(from + 1))
				count[sob.pulse[from].sensor & 31]--;
			if (count[p->sensor & 31])
				for (uint32_t k = from;; k = RING(k + 1)) {
					if (sob.pulse[k].sensor == p->sensor) {
						sob.pulse[k].flags |= P_CROWDED;
						sob.stat[S_CROWDED]++;
					}

					if (k == i)
						break;
				}
		}

		count[p->sensor & 31]++;
	}
}

void sob_begin(void)
{
	uint32_t bits = 0;

	while (!(xTaskNotifyWait(0, NOTE_READY, &bits, portMAX_DELAY) &&
	         (bits & NOTE_READY))) {
	}

	debug_log("[sob] background init complete\n");
}

void sob_step(void)
{
	uint32_t bits = 0;
	if (xTaskNotifyWait(0, 0xFFFFFFFF, &bits, 1) && (bits & NOTE_RESET)) {
		taskENTER_CRITICAL();
		wipe();
		taskEXIT_CRITICAL();
	}

	int64_t now = fpga_now();
	if (!sob.raw)
		mark_crowds();

	match(now);
	sort_out(now);

	if (look_for_new(now))
		xTaskNotify(background, NOTE_SEARCH, eSetBits);

	report(now);
	schedule_beams_step();
	light_watch_step();
}

static bool __attribute__((noinline)) search_some(void)
{
	if (!sob.searching)
		return false;
	if (sob.resetting) {
		debug_log("[sob] base search cancelled\n");
		return true;
	}

	int32_t r = code_search_on(&sob.search, 10000);
	if (r == NOTHING) {
		if (++sob.tried >= 32)
			return true;

		code_search_code(&sob.search,
		                 sob_channels[sob.order[sob.tried >> 1]]
		                         .code[sob.tried & 1]);
		return false;
	}

	if (r == MORE)
		return false;

	int32_t bits = sob.search.n, n = 1;
	for (int j = 0; j < 3; j++) {
		const struct extra *x = &sob.extra[j];
		int32_t places;

		if (!x->n)
			continue;

		memcpy(&places, &x->time, 4);
		if (code_find_near(sob.search.code, places + r, x->data,
		                   x->mask, 3, x->errors) != NOTHING) {
			n++;
			bits += x->n;
		}
	}

	if (bits < 32 || n < 2)
		return false;

	sob.found_bits = bits;
	sob.found_pos = r;
	sob.found_n = n;

	return true;
}

static void first_in_order(uint8_t k)
{
	uint8_t old[17];
	uint32_t used = 0, i = 0;

	old[0] = k;
	memcpy(old + 1, sob.order, 16);

	for (int n = 0; n < 16; n++) {
		while (i < 17 && (used & (1u << old[i])))
			i++;

		sob.order[n] = i < 17 ? old[i++] : __builtin_ctz(~used);
		used |= 1u << sob.order[n];
	}

	FAIL_IF(used != 0xFFFF);
}

static float hits_a_second(const struct base *s)
{
	return s->channel ? (float)FPGA_SECOND / s->period * s->hit_rate : 0;
}

static void __attribute__((noinline)) adopt(void)
{
	const struct channel *ch = &sob_channels[sob.order[sob.tried >> 1]];
	uint8_t k = ch - sob_channels;
	float least = sob.lost_rate * 0.25f;
	int slot = -1;

	first_in_order(k);
	for (int b = 0; b < BASES; b++) {
		struct base *s = &sob.base[b];
		if (s->channel == ch) {
			slot = b;
			break;
		}

		if (!s->channel && slot == -1) {
			slot = b;
			least = -1.0f;
			continue;
		}

		if (s->locked <= LOCKED)
			continue;

		float r = hits_a_second(s);
		if (r < least) {
			slot = b;
			least = r;
		}
	}

	if (slot == -1)
		return;

	struct base *s = &sob.base[slot];

	if (s->channel == ch) {
		int32_t d = nearest((float)(int32_t)((uint32_t)sob.search_time -
		                                     (uint32_t)s->sync) /
		                    s->rate) -
		            sob.found_pos * 8;

		d %= ch->period;
		if (d < 0)
			d += ch->period;
		if (ch->period - d <= d)
			d = ch->period - d;
		if (d < 500) {
			if (sob.search_time < s->sync) {
				debug_log(
					"[sob] Ignored; saw syncs after search start\n");
				return;
			}

			if (s->locked < LOCKED) {
				debug_log(
					"[sob] Still in startup; re-acquire\n");
				forget(slot);
			}
		} else {
			int64_t idle = sob.search_time - s->sync;
			if (idle <= 2 * FPGA_SECOND) {
				debug_log("[sob] Ignore conflicting base\n");
				lep_conflict(ch->name[0]);
				return;
			}

			debug_log(
				"[sob] Replace base of same channel idle for %dms\n",
				(int)((int32_t)idle / FPGA_MS));
			forget(slot);
		}
	} else if (s->channel)
		debug_log(
			"[sob] Replace channel %s which is getting %d hits/s\n",
			s->channel->name, (int)hits_a_second(s));

	if (s->channel != ch) {
		forget(slot);
		s->channel = ch;
		s->rate_error = 0;
		s->total = s->locked = 0;
		s->hit_rate = 0;
		s->flags = 0;
		sob.slow ^= 1u << k;
		if (sob.slow & (1u << k))
			s->flags |= B_SLOW;
	}

	s->rate = s->rate_error + 1.0f;
	s->period = (float)ch->period * s->rate;
	s->period_error = s->period - (float)ch->period;
	s->sync = s->next =
		sob.search_time - nearest((float)(sob.found_pos * 8) * s->rate);
	s->due = s->sync + (uint32_t)(s->period * 0.95f);
	if (s->due <= sob.next_due)
		sob.next_due = s->due;

	s->first_pos = s->last_pos = 0;
	s->first_time = s->last_time = 0;
	s->hits = 0;
	s->flags &= ~(B_NEW_HITS | B_TIMED | B_OLD_HITS);
	sob.search_after = fpga_now() + 21 * FPGA_MS;
}

static void __attribute__((noinline)) count_lost(uint32_t tick)
{
	uint32_t took = tick - sob.rate_tick;
	if (took <= 50)
		return;
	if (took < 1000) {
		float k = 1000.0f / (float)took;

		sob.lost_rate += ((float)sob.lost * k - sob.lost_rate) * 0.25f;
		sob.dark_rate += ((float)sob.dark * k - sob.dark_rate) * 0.25f;
	}

	sob.lost = sob.dark = 0;
	sob.rate_tick = tick;
}

void sob_search_begin(void)
{
	codes_init();
	xTaskNotify(task, NOTE_READY, eSetBits);
}

void sob_search_step(void)
{
	uint32_t bits;

	xTaskNotifyWait(0, 0xFFFFFFFF, &bits, sob.searching ? 0 : 50);
	if (search_some()) {
		taskENTER_CRITICAL();
		sob.searching = 0;

		if (!sob.resetting && sob.found_n)
			adopt();

		taskEXIT_CRITICAL();
	}

	count_lost(xTaskGetTickCount());
}

void sob_reset(void)
{
	debug_log("[sob] reset\n");
	xTaskNotify(task, NOTE_RESET, eSetBits);
}

bool sob_steady(void)
{
	bool any = false;

	for (int b = 0; b < BASES; b++) {
		if (!sob.base[b].channel)
			continue;
		if (sob.base[b].locked < LOCKED)
			return false;

		any = true;
	}

	return any;
}

bool sob_hungry(void)
{
	return sob.searching || sob.lost_rate >= 150.0f;
}

void sob_set_raw(bool on)
{
	sob.raw = on;
}

void sob_start(uint8_t sensor)
{
	/* how well the bits must fit a pulse, for each kind of light sensor */
	static const int32_t fit[5][2][3][2] = {
		{ { { -27887, 5560361 }, { 2152, 2075390 }, { -4625, 3342860 } },
		  { { -15427, -3758354 },
		    { -5439, -8281770 },
		    { -11124, -5451002 } } },
		{ { { -10440, 4106119 },
		    { -1161, 2722539 },
		    { -2159, 3217429 } },
		  { { -11652, -4697150 },
		    { -1612, -8037181 },
		    { -1847, -5948500 } } },
		{ { { -7787, 2996988 }, { -4810, 2502443 }, { -1982, 956002 } },
		  { { -8665, -7385567 },
		    { -7230, -5256128 },
		    { -9179, -5122795 } } },
		{ { { -9245, 3157105 }, { -1292, 1849126 }, { -219, 1721963 } },
		  { { -17964, -3420524 },
		    { -311, -11879939 },
		    { -17961, -3451250 } } },
		{ { { -6449, 3306240 }, { -2355, 2752139 }, { -1239, 2588046 } },
		  { { -14720, -2635018 },
		    { 226, -7192492 },
		    { -7546, -3811039 } } },
	};
	static const char *const names[5] = { "Triad TS-4231 (BWD)",
	                                      "Triad TS-4631 (ANT)", "NFR Kilo",
	                                      "NFR Kilo 2 LP",
	                                      "OSRAM SFH5750" };
	int k = sensor == SENSOR_TS4631    ? 1 :
	        sensor == SENSOR_KILO      ? 2 :
	        sensor == SENSOR_KILO_2_LP ? 3 :
	        sensor == SENSOR_SFH5750   ? 4 :
	                                     0;

	wipe();
	first_in_order(0);
	sob.near = fit[k][0];
	sob.far = fit[k][1];
	debug_log("[sob] configured for %s\n", k || sensor == SENSOR_TS4231 ?
	                                               names[k] :
	                                               "unknown sensor type");
	task = sob_task_start();
	background = sob_search_task_start();
}
