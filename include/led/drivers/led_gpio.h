/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef LED_GPIO_H
#define LED_GPIO_H

#include "led.h"

extern const struct led_driver led_pins;
void led_gpio_colour(int8_t led, uint32_t c);

#endif
