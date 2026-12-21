/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "stopwatch.h"
#include "debug.h"
#include "ticks.h"
#include "FreeRTOS.h"
#include "task.h"

static struct {
	uint8_t started;
	uint32_t wraps, last;
	double hz, per_ms, per_us;
} s;
static struct stopwatch all[8];

static void watch(uint32_t unused)
{
	(void)unused;
	if (DWT->CYCCNT < s.last)
		s.wraps++;

	s.last = DWT->CYCCNT;
}

void stopwatch_init(void)
{
	CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
	DWT->CYCCNT = 0;
	DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
	s.hz = (double)MCK_HZ;
	s.per_ms = (double)MCK_HZ / 1000.0;
	s.per_us = (double)MCK_HZ / 1000000.0;
	s.started = 1;
	tick_after(watch, 2000, false, 0);
	s.wraps = 0;
	s.last = DWT->CYCCNT;
}

uint32_t time_ms(void)
{
	if (!s.started)
		stopwatch_init();
	return (uint32_t)((uint64_t)xTaskGetTickCount() /
	                  (1000 / configTICK_RATE_HZ));
}

struct stopwatch *stopwatch_new(void)
{
	if (!s.started)
		stopwatch_init();
	for (unsigned i = 0; i < 8; i++) {
		struct stopwatch *t = &all[i];
		if (t->used)
			continue;

		t->start = DWT->CYCCNT;
		t->stop = 0;
		t->wraps = s.wraps;
		t->used = 1;
		return t;
	}

	debug_log("timer_create(): none available.\n");
	return 0;
}

void stopwatch_restart(struct stopwatch *t)
{
	t->start = DWT->CYCCNT;
	t->stop = 0;
	t->wraps = s.wraps;
}

static uint64_t cycles(struct stopwatch *t)
{
	uint32_t now = t->stop;
	if (!now)
		now = DWT->CYCCNT;

	watch(0);
	uint32_t rounds = s.wraps - t->wraps;

	if (t->start > now)
		rounds--;
	return ((uint64_t)rounds << 32) + (uint32_t)(now - t->start);
}

uint64_t stopwatch_us(struct stopwatch *t)
{
	return (uint64_t)((double)cycles(t) / s.per_us);
}

uint64_t stopwatch_ms(struct stopwatch *t)
{
	return (uint64_t)((double)cycles(t) / s.per_ms);
}
