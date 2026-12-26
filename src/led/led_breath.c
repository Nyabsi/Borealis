/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "led_breath.h"
#include "led.h"
#include "led_gpio.h"
#include "led_lp5562.h"
#include "ticks.h"

#define BREATHE_STEP_MS 20u
#define BREATHE_FADE_MS 2000u

static struct {
	bool on;
	int8_t led;
	uint32_t t;
	uint32_t c[3];
} breath;

static uint8_t mix(uint8_t a, uint8_t b, uint32_t e)
{
	return (uint8_t)((a * (65536u - e) + b * e + 32768u) >> 16);
}

static void breathe_step(uint32_t unused)
{
	(void)unused;
	if (!breath.on)
		return;

	uint32_t k = breath.t / BREATHE_FADE_MS % 3,
		 f = (breath.t % BREATHE_FADE_MS) * 65536u / BREATHE_FADE_MS;
	/* eased in and out */
	uint32_t e =
		(uint32_t)(((uint64_t)f * f * (3u * 65536u - 2u * f)) >> 32);
	uint32_t a = breath.c[k], b = breath.c[(k + 1) % 3], c = 0;

	for (unsigned sh = 0; sh <= 16; sh += 8)
		c |= (uint32_t)mix((uint8_t)(a >> sh), (uint8_t)(b >> sh), e)
		     << sh;

	led_gpio_colour(breath.led, c);
	breath.t = (breath.t + BREATHE_STEP_MS) % (3u * BREATHE_FADE_MS);
}

bool led_breathe_stop(int8_t led)
{
	if (!breath.on || (led != LED_ALL && led != breath.led))
		return false;

	tick_cancel(breathe_step, 0);
	breath.on = false;

	return true;
}

void led_breathe(int8_t led, uint32_t c0, uint32_t c1, uint32_t c2)
{
	if (breath.on && breath.led == led)
		return;

	/* led.c must know what the LED shows */
	led_set(led, c0, 0, 0, 0);
	breath.on = true;
	breath.led = led;
	breath.t = 0;
	breath.c[0] = c0;
	breath.c[1] = c1;
	breath.c[2] = c2;

	if (led_driver_of(led) != &led_pins) {
		/* the chip fades by itself */
		breath.on = led_lp5562_fade(led, breath.c, BREATHE_FADE_MS);
		return;
	}

	breathe_step(0);
	tick_after(breathe_step, BREATHE_STEP_MS, false, 0);
}
