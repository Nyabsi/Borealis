/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef LED_LP5562_H
#define LED_LP5562_H

#include "common.h"
#include "led.h"

extern const struct led_driver led_lp5562;
bool led_lp5562_fade(int8_t led, const uint32_t c[3], uint32_t ms);

#endif
