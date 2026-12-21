/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef LED_BREATH_H
#define LED_BREATH_H

#include "common.h"

void led_breathe(int8_t led, uint32_t c0, uint32_t c1, uint32_t c2);
bool led_breathe_stop(int8_t led);

#endif
