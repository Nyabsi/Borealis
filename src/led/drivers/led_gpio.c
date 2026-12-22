/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "led_gpio.h"
#include "fault.h"
#include "pins.h"
#include "ticks.h"
#include "timer_manager.h"
#include <string.h>

static const struct led_place *pin_list;
static bool blink_first; /* one for all the LEDs, and never reset */
static struct led_show shown[LEDS];

static uint8_t level[LEDS][3];
static uint16_t sum[LEDS][3];
static bool dimming;

static void dim(uint32_t unused)
{
	(void)unused;
	for (uint8_t led = 0; led < LEDS; led++)
		for (uint8_t i = 0; i < 3; i++) {
			if (level[led][i] == 0 || level[led][i] == 0xFF)
				continue;

			sum[led][i] += level[led][i];
			bool on = sum[led][i] >= 0xFF;
			if (on)
				sum[led][i] -= 0xFF;

			pin_set_active(pin_list[led].at[i], on);
		}
}

static void part(int8_t led, uint8_t i, uint8_t v)
{
	uint8_t pin = pin_list[led].at[i];
	if (pin == PIN_NONE)
		return;

	bool here = pin_hw(pin) <= 0x2F; /* on this chip */
	if (v && v != 0xFF && !here) {
		pin_select(pin, true);
		pin_setup(pin);
		return;
	}

	level[led][i] = here ? v : 0;
	if (v == 0 || v == 0xFF)
		tm_stop(tm_output_of_pin(pin));

	pin_select(pin, false);
	pin_setup(pin);
	pin_set_active(pin, v);
}

void led_gpio_colour(int8_t led, uint32_t c) /* 0xRRGGBB */
{
	bool some = false;

	part(led, 0, (uint8_t)(c >> 16));
	part(led, 1, (uint8_t)(c >> 8));
	part(led, 2, (uint8_t)c);

	for (uint8_t k = 0; k < 3 * LEDS; k++)
		if (level[k / 3][k % 3] && level[k / 3][k % 3] != 0xFF)
			some = true;
	if (some && !dimming)
		tick_after(dim, 1, false, 0);
	if (!some && dimming)
		tick_cancel(dim, 0);

	dimming = some;
}

static void pins_blink(uint32_t led)
{
	led_gpio_colour((int8_t)led, blink_first ? shown[(int8_t)led].first :
	                                           shown[(int8_t)led].second);
	blink_first = !blink_first;
}

static int pins_set(int8_t led, const struct led_show *s)
{
	shown[led] = *s;
	led_gpio_colour(led, s->first);

	if (s->period)
		tick_after(pins_blink, s->period, false, (uint32_t)led);
	else
		tick_cancel(pins_blink, (uint32_t)led);
	return 0;
}

static int pins_glow(int8_t led, const struct led_show *s)
{
	pins_set(led, s);
	return 1;
}

static int pins_off(int8_t led)
{
	memset(&shown[led], 0, sizeof shown[led]);
	pins_set(led, &shown[led]);

	return 0;
}

static int pins_start(const struct led_place *list, uint8_t count)
{
	pin_list = list;
	FAIL_IF(count > LEDS);

	for (uint8_t i = 0; i < count; i++)
		if (list[i].driver == &led_pins)
			led_gpio_colour((int8_t)i, shown[i].first);
	return 0;
}

static int pins_sync(int8_t led)
{
	(void)led;
	return 0;
}

const struct led_driver led_pins = { pins_start, pins_off, pins_set, pins_glow,
                                     pins_sync };
