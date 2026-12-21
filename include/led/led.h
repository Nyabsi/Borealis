/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef LED_H
#define LED_H

#include "common.h"

/* colours 0xWWRRGGBB; ms; status 0 steady, 1 blinking, 2 glowing */
struct led_show {
	uint32_t first, second, period;
	uint8_t status, unused[3];
};

struct led_driver;

/* at holds the red, green and blue pins, for an LP5562 at[0] is its number on the I2C bus */
struct led_place {
	const struct led_driver *driver;
	uint8_t at[3];
};

struct led_driver {
	int (*start)(const struct led_place *list, uint8_t count);
	int (*off)(int8_t led);
	int (*set)(int8_t led, const struct led_show *s);
	int (*glow)(int8_t led, const struct led_show *s);
	int (*sync)(int8_t led);
};

#define LEDS 3
#define LED_ALL LEDS /* in place of an LED's number, every LED */

void led_set(int8_t led, uint32_t first, uint32_t second, uint32_t period,
             uint32_t delay);
void led_off_one(int8_t led);
void led_init(const struct led_place *l, uint8_t n);
void led_drivers_start(void);
void led_off(void);
void led_now(uint32_t colour);
const struct led_driver *led_driver_of(int8_t led);

#endif
