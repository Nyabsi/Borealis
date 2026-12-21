/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "sweeps.h"
#include "fpga_time.h"
#include <stdlib.h>
#include <string.h>

#define US FPGA_US
#define NEAR (1000 * US)
#define MARGIN (200 * US)
#define MARGIN_STILL (100 * US)
#define MARGIN_UNTIMED (300 * US)
#define MARGIN_OLD (200 * US)
#define MARGIN_MOST (1000 * US)

/* one of a base station's two planes of light, as it passes over the tracker once a turn */
static struct sweep {
	uint32_t first, last; /* flashes of the latest pass */
	uint32_t before;      /* the middle of the pass before */
	uint32_t period;
	int32_t drift; /* how much later every turn */
	uint32_t gap;  /* turns between those two passes */
	uint8_t base;
	bool used, timed;
} sweeps[12];

#define COUNT (sizeof sweeps / sizeof *sweeps)

static uint32_t middle(const struct sweep *s)
{
	return s->first + (s->last - s->first) / 2;
}

static int32_t shift(const struct sweep *s, int32_t turns)
{
	return s->timed && turns <= 2 ? s->drift * turns : 0;
}

static bool still;

void sweeps_still(bool on)
{
	still = on;
}

uint32_t sweeps_of(uint8_t base)
{
	uint32_t n = 0;

	for (uint32_t i = 0; i < COUNT; i++)
		n += sweeps[i].used && sweeps[i].timed &&
		     sweeps[i].base == base;
	return n;
}

static int32_t reach(const struct sweep *s, int32_t turns)
{
	int32_t half = (int32_t)(s->last - s->first) / 2, margin;

	if (turns > 2)
		margin = MARGIN_OLD;
	else if (!s->timed)
		margin = MARGIN_UNTIMED;
	else
		margin =
			(still ? MARGIN_STILL : MARGIN) + abs(s->drift) * turns;
	return half + (margin > MARGIN_MOST ? MARGIN_MOST : margin);
}

static struct sweep *place(uint32_t time)
{
	struct sweep *oldest = &sweeps[0];

	for (uint32_t i = 0; i < COUNT; i++) {
		struct sweep *s = &sweeps[i];
		if (!s->used)
			return s;
		if (time - s->last > time - oldest->last)
			oldest = s;
	}

	return oldest;
}

bool sweeps_seen(uint8_t base, uint32_t time, uint32_t period)
{
	struct sweep *s = 0;
	int32_t turns = 0, off = NEAR;

	for (uint32_t i = 0; i < COUNT; i++) {
		struct sweep *x = &sweeps[i];
		if (!x->used || x->base != base)
			continue;

		int32_t since = (int32_t)(time - middle(x)), n = 0;
		if (since > 0)
			n = (since + (int32_t)period / 2) / (int32_t)period;

		since -= n * (int32_t)period;
		if (abs(since) >= abs(off))
			continue;

		s = x;
		turns = n;
		off = since;
	}

	if (!s) {
		s = place(time);
		*s = (struct sweep){ .first = time,
		                     .last = time,
		                     .period = period,
		                     .base = base,
		                     .used = true };
		return false;
	}

	if (!turns) {
		if ((int32_t)(time - s->first) < 0)
			s->first = time;
		if ((int32_t)(time - s->last) > 0)
			s->last = time;
		return true;
	}

	bool expected = turns == 1 && abs(off - shift(s, 1)) <= reach(s, 1);
	uint32_t m = middle(s);
	s->timed = s->gap && s->gap <= 2 && turns <= 2;
	s->drift = s->timed ? (int32_t)(m - s->before - s->gap * s->period) /
	                              (int32_t)s->gap :
	                      0;
	s->before = m;
	s->gap = (uint32_t)turns;
	s->period = period;
	s->first = s->last = time;

	return expected;
}

static void sooner(uint32_t now, uint32_t *next, uint32_t t)
{
	if (t - now < *next - now)
		*next = t;
}

bool sweeps_due(uint32_t now, uint32_t lead, uint32_t *next)
{
	bool due = false;

	for (uint32_t i = 0; i < COUNT; i++) {
		const struct sweep *s = &sweeps[i];
		if (!s->used)
			continue;

		int32_t since = (int32_t)(now - middle(s)),
			n = since > 0 ? since / (int32_t)s->period : 0;
		for (int32_t k = n ? n : 1; k <= n + 1; k++) {
			uint32_t at = middle(s) + (uint32_t)k * s->period +
			              (uint32_t)shift(s, k),
				 around = (uint32_t)reach(s, k);
			if ((int32_t)(now - at - around) >= 0)
				continue;
			if ((int32_t)(now - at + around + lead) >= 0) {
				due = true;
				sooner(now, next, at + around);
			} else
				sooner(now, next, at - around - lead);
		}
	}

	return due;
}

void sweeps_drop(uint32_t now, uint32_t turns)
{
	for (uint32_t i = 0; i < COUNT; i++)
		if (sweeps[i].used &&
		    (int32_t)(now - sweeps[i].last) >
		            (int32_t)(turns * sweeps[i].period +
		                      sweeps[i].period / 2))
			sweeps[i].used = false;
}

void sweeps_forget(uint8_t base)
{
	for (uint32_t i = 0; i < COUNT; i++)
		if (sweeps[i].base == base)
			sweeps[i].used = false;
}

void sweeps_clear(void)
{
	memset(sweeps, 0, sizeof sweeps);
}

uint32_t sweeps_count(void)
{
	uint32_t n = 0;

	for (uint32_t i = 0; i < COUNT; i++)
		n += sweeps[i].used;
	return n;
}
