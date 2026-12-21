/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "sob_codes.h"
#include "config.h"
#include "fault.h"
#include "utils.h"
#include <string.h>

struct code sob_codes[32];
struct channel sob_channels[16];

static uint32_t step(uint32_t s, uint32_t taps)
{
	return s << 1 ^ (taps & (uint32_t)((int32_t)s >> 31));
}

static uint32_t jump(uint32_t s, const uint32_t m[17])
{
	uint32_t r = 0;

	for (int i = 0; i < 17; i++)
		if (s & (1u << (15 + i)))
			r ^= m[i];
	return r;
}

static void jump_table(uint32_t m[17], uint32_t taps, int steps)
{
	for (int i = 0; i < 17; i++) {
		m[i] = 1u << (15 + i);
		for (int k = 0; k < steps; k++)
			m[i] = step(m[i], taps);
	}
}

static uint16_t *states(const struct code *c)
{
	return (uint16_t *)work_area + c->index;
}

static uint16_t *tops(const struct code *c)
{
	return (uint16_t *)(work_area + 0x7380) + (c->index >> 4);
}

void codes_init(void)
{
	static const struct {
		uint32_t period;
		uint32_t taps[2], length;
	} k[16] = {
		{ 959000, { 0x1A4B8000, 0x207E8000 }, 119875 },
		{ 957000, { 0xD6FF8000, 0xE6FC8000 }, 119625 },
		{ 953000, { 0x779D8000, 0x8B198000 }, 119125 },
		{ 949000, { 0xE31E8000, 0xAA518000 }, 118626 },
		{ 947000, { 0xEEEA8000, 0x889B8000 }, 118375 },
		{ 943000, { 0x96EA8000, 0xF8998000 }, 117876 },
		{ 941000, { 0x0BD48000, 0xCEF38000 }, 117625 },
		{ 939000, { 0xBA6C8000, 0xAFE98000 }, 117375 },
		{ 937000, { 0x05298000, 0x9E4D8000 }, 117125 },
		{ 929000, { 0x2C5C8000, 0x82758000 }, 116125 },
		{ 919000, { 0x2B018000, 0x891E8000 }, 114875 },
		{ 911000, { 0x26748000, 0x4E3E8000 }, 113875 },
		{ 907000, { 0xB6398000, 0x4CFC8000 }, 113375 },
		{ 901000, { 0x28758000, 0x6E728000 }, 112625 },
		{ 893000, { 0xE93C8000, 0xD30C8000 }, 111626 },
		{ 887000, { 0x0AEC8000, 0xB1D38000 }, 110876 },
	};

	static const char names[] =
		"A\0B\0C\0D\0E\0F\0G\0H\0I\0J\0K\0L\0M\0N\0O\0P";
	uint32_t index = 0;

	/* never given back, as nothing can take the work area afterwards */
	uint8_t *area = work_area_take(0x7AB8);
	FAIL_IF(!area);
	memset(area, 0, 0x7AB8);

	for (int i = 0; i < 32; i++) {
		struct code *c = &sob_codes[i];
		uint32_t n = k[i / 2].length >> 8, s = 0x80000000;

		c->taps = k[i / 2].taps[i & 1];
		c->period = k[i / 2].length;
		c->start = s;
		c->index = index;
		FAIL_IF((uint8_t *)(tops(c) + ((int32_t)n + 15) / 16) >
		        area + 0x7AB8);
		jump_table(c->by64, c->taps, 64);
		jump_table(c->by128, c->taps, 128);

		for (uint32_t j = 0; j < n; j++) {
			states(c)[j] = s >> 15;
			if (s >> 31)
				tops(c)[j >> 4] |= 1u << (j & 15);

			s = jump(jump(s, c->by128), c->by128);
		}

		index += (n + 16) & ~15u;
		sob_channels[i / 2].name = names + (i / 2) * 2;
		sob_channels[i / 2].period = k[i / 2].period;
		sob_channels[i / 2].code[i & 1] = c;
	}
}

static uint32_t state_at(const struct code *c, int32_t pos)
{
	int32_t k = pos >> 8, r = pos & 0xFF;
	uint32_t s = (uint32_t)states(c)[k] << 15;

	if (tops(c)[k / 16] & (1u << (k & 15)))
		s |= 0x80000000;
	if (r >= 128) {
		s = jump(s, c->by128);
		r -= 128;
	}

	if (r >= 64) {
		s = jump(s, c->by64);
		r -= 64;
	}

	while (r--)
		s = step(s, c->taps);
	return s;
}

static uint32_t ones(uint32_t x)
{
	return __builtin_popcount(x);
}

int32_t code_longest(uint32_t *data, uint32_t *mask, int32_t *offset)
{
	uint32_t m = *mask;
	int32_t best = 0, high = 0, low = 0;

	if (!m)
		return 0;
	do {
		int32_t h = 31 - __CLZ(m), l = 0;
		if (h) {
			uint32_t gaps = (0xFFFFFFFFu >> (32 - h)) & ~m;
			if (gaps)
				l = 32 - __CLZ(gaps);
		}

		if (h - l + 1 > best) {
			best = h - l + 1;
			high = h;
			low = l;
		}

		if (!l)
			break;

		m &= 0xFFFFFFFFu >> (32 - l);
	} while (m);
	if (!best)
		return 0;

	*mask = best == 32 ? 0xFFFFFFFFu : (1u << best) - 1;
	*data = (*data >> low) & *mask;
	*offset = (31 - high) * 8;
	return best;
}

int32_t code_find_near(const struct code *c, int32_t pos, uint32_t data,
                       uint32_t mask, int32_t around, int32_t errors)
{
	uint32_t wanted = data & mask, seen = 0;
	int32_t best = NOTHING;

	if ((uint32_t)(pos + around) > c->period)
		return NOTHING;

	int32_t from = pos > around ? -around : -pos;
	uint32_t s = state_at(c, pos + from);
#define NEXT() (s = step(s, c->taps), 0)
	for (int32_t n = 31 - __CLZ(mask); n > 0; n--) {
		seen = seen << 1 | s >> 31;
		NEXT();
	}

	for (int32_t at = from; around >= at; at++) {
		uint32_t wrong = (seen & mask) ^ wanted;
		if (!wrong) {
			if (at >= 0)
				return at;

			around = -at;
			best = at;
			errors = 0;
		} else if (errors > 0) {
			int32_t n = ones(wrong);
			if (n < errors ||
			    (n == errors &&
			     (best == NOTHING ||
			      (at < 0 ? -at : at) <
			              (best < 0 ? -best : best)))) {
				best = at;
				errors = n;
			}
		}

		seen = seen << 1 | s >> 31;
		NEXT();
	}

	return best;
}

static void eight(struct search *s)
{
	uint32_t out = 0;

	for (int i = 0; i < 8; i++) {
		out = out << 1 | s->state >> 31;
		s->state = step(s->state, s->code->taps);
	}

	s->seen = s->seen << 8 | out;
}

void code_search_code(struct search *s, const struct code *c)
{
	s->code = c;
	s->state = c->start;
	s->seen = 0;
	s->pos = 0;
	while (s->n >= s->pos + 8) {
		eight(s);
		s->pos += 8;
	}

	s->end = c->period;
	s->maybe = s->n == s->pos && s->target == s->seen;
}

void code_search_begin(struct search *s, const struct code *c, uint32_t data,
                       int32_t n)
{
	if (n > 24) {
		data >>= n - 24;
		n = 24;
	}

	s->target = data & ((1u << n) - 1);
	s->n = n;
	memset(s->high, 0, sizeof s->high);
	memset(s->low, 0, sizeof s->low);

	for (int k = 0; k < 8; k++) {
		uint32_t t = s->target << k;

		/* bits of the byte before that can be anything */
		int free = 16 - n - k;

		for (int j = 0; j < 1 << k; j++)
			s->low[(t & 0xFF) | j] |= 1u << k;
		if (free <= 0)
			s->high[(t >> 8) & 0xFF] |= 1u << k;
		else
			for (int j = 0; j < 1 << free; j++)
				s->high[((j << (8 - free)) | ((t >> 8) & 0xFF)) &
				        0xFF] |= 1u << k;
	}

	code_search_code(s, c);
}

int32_t code_search_on(struct search *s, int32_t most)
{
	int32_t result = MORE, limit;

	if ((uint32_t)s->end < (uint32_t)s->pos)
		return NOTHING;

	limit = most ? s->pos + most : s->end;
	if ((uint32_t)s->end <= (uint32_t)limit) {
		limit = s->end;
		result = NOTHING;
	}

	for (;;) {
		while (s->maybe) {
			int bit = __builtin_ctz(s->maybe);

			s->maybe &= ~(1u << bit);

			if (((s->seen >> bit) & ((1u << s->n) - 1)) ==
			    s->target) {
				result = s->pos - s->n - bit;
				goto done;
			}
		}

		if ((uint32_t)s->pos > (uint32_t)limit)
			goto done;
		for (int twice = 0; twice < 2 && !s->maybe; twice++) {
			uint8_t before = s->seen;

			eight(s);
			s->maybe = s->high[before] & s->low[s->seen & 0xFF];
			s->pos += 8;
		}
	}
done:
	return s->end >= result ? result : NOTHING;
}
