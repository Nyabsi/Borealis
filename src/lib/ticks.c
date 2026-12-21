/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "ticks.h"
#include "fault.h"
#include "FreeRTOS.h"
#include "timers.h"

static struct {
	void (*f)(uint32_t);
	uint32_t arg, count, period;
	bool once;
} t[20];

void tick_cancel(void (*f)(uint32_t), uint32_t arg)
{
	uint32_t m = portSET_INTERRUPT_MASK_FROM_ISR();

	for (int i = 0; i < 20; i++)
		if (t[i].f == f && t[i].arg == arg)
			t[i].f = 0;

	portCLEAR_INTERRUPT_MASK_FROM_ISR(m);
}

void tick_after(void (*f)(uint32_t), uint32_t ms, bool once, uint32_t arg)
{
	FAIL_IF(ms >= 0xFFFFE0BF);
	tick_cancel(f, arg);
	uint32_t m = portSET_INTERRUPT_MASK_FROM_ISR();
	int i;
	for (i = 0; i < 20; i++) {
		if (t[i].f)
			continue;

		t[i].once = once;
		t[i].arg = arg;
		t[i].period = ms;
		t[i].count = 0;
		t[i].f = f;
		break;
	}

	portCLEAR_INTERRUPT_MASK_FROM_ISR(m);
	FAIL_IF(i == 20);
}

static void run(TimerHandle_t h)
{
	(void)h;
	for (int i = 0; i < 20; i++) {
		void (*f)(uint32_t) = t[i].f;

		if (!f || ++t[i].count < t[i].period)
			continue;

		t[i].count = 0;
		if (t[i].once)
			t[i].f = 0;

		f(t[i].arg);
	}
}

void ticks_start(void)
{
	static StaticTimer_t s;
	TimerHandle_t t = xTimerCreateStatic("SysTick", 1, pdTRUE, 0, run, &s);

	FAIL_IF(!t);
	FAIL_IF(xTimerStart(t, 0) != pdPASS);
}
