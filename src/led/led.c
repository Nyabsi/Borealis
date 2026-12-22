/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "led.h"
#include "fault.h"
#include "led_breath.h"
#include "led_gpio.h"
#include "led_lp5562.h"
#include "ticks.h"
#include <string.h>

static const struct led_driver *const drivers[2] = { &led_pins, &led_lp5562 };
static const struct led_place *list;
static uint8_t count;
static struct led_show want[LEDS], now[LEDS]; /* wanted, and shown now */
static bool waiting[LEDS]; /* a wanted one waits for its delay */

static bool same(const struct led_show *a, const struct led_show *b)
{
	return a->first == b->first && a->second == b->second &&
	       a->period == b->period && a->status == b->status;
}

static uint32_t with_white(uint32_t c)
{
	uint32_t w = c >> 24, r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF,
		 b = c & 0xFF;
	if (w)
		return w * 0x01010101u;
	if (b == g && g == r)
		return c | b << 24;
	return c;
}

static void make_it_so(uint32_t n)
{
	int8_t led = (int8_t)n;

	waiting[led] = false;

	if (same(&now[led], &want[led]))
		return;
	if (want[led].status == 2)
		list[led].driver->glow(led, &want[led]);
	else
		list[led].driver->set(led, &want[led]);

	now[led] = want[led];
}

static void sync(uint32_t led)
{
	list[(int8_t)led].driver->sync((int8_t)led);
}

__attribute__((noinline, used)) void led_set(int8_t led, uint32_t first,
                                             uint32_t second, uint32_t period,
                                             uint32_t delay)
{
	if (led == LED_ALL) {
		for (int8_t i = 0; i < count; i++)
			led_set(i, first, second, period, delay);
		if (period)
			for (int8_t i = 0; i < count; i++)
				/* blinking chips drift apart */
				tick_after(sync, period * 6, false,
				           (uint32_t)i);
		return;
	}

	tick_cancel(sync, (uint32_t)led);
	if (led < 0 || led >= count)
		ASSERT_FAILED();
	if (led_breathe_stop(led)) /* mid-fade, not what was set */
		memset(&now[led], 0, sizeof now[led]);
	if (waiting[led]) {
		tick_cancel(make_it_so, (uint32_t)led);
		waiting[led] = false;
	}

	memset(&want[led], 0, sizeof want[led]);
	want[led].first = with_white(first);
	want[led].second = with_white(second);
	want[led].period = period;
	want[led].status = period != 0;
	if (same(&now[led], &want[led]))
		return;
	if (!delay) {
		make_it_so((uint32_t)led);
		return;
	}

	tick_after(make_it_so, delay, true, (uint32_t)led);
	waiting[led] = true;
}

__attribute__((noinline, used)) void led_off_one(int8_t led)
{
	if (led == LED_ALL) {
		for (int8_t i = 0; i < count; i++)
			led_off_one(i);
		return;
	}

	led_breathe_stop(led);
	FAIL_IF(led < 0 || led >= count);

	if (waiting[led]) {
		tick_cancel(make_it_so, (uint32_t)led);
		waiting[led] = false;
	}

	memset(&now[led], 0, sizeof now[led]);
	list[led].driver->off(led);
}

void led_now(uint32_t colour)
{
	led_set(LED_ALL, colour, 0, 0, 0);
}

void led_off(void)
{
	led_off_one(LED_ALL);
}

void led_drivers_start(void)
{
	for (unsigned i = 0; i < 2; i++)
		if (drivers[i]->start(list, count))
			break;
}

__attribute__((noinline, used)) void led_init(const struct led_place *l,
                                              uint8_t n)
{
	FAIL_IF(n > LEDS);
	list = l;
	count = n;

	for (unsigned i = 0; i < LEDS; i++) {
		memset(&want[i], 0, sizeof want[i]);
		memset(&now[i], 0, sizeof now[i]);
		waiting[i] = false;
	}

	led_drivers_start();
}

const struct led_driver *led_driver_of(int8_t led)
{
	return list[led].driver;
}
