/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef TIMER_MANAGER_H
#define TIMER_MANAGER_H

#include "common.h"

void timer_init(void);

uint8_t tm_output_of_pin(uint8_t pin);
int tm_wave(uint8_t output, bool anew, float duty, float hz);
int tm_repeat(uint8_t output, bool on);
int tm_callback(uint8_t output, uint8_t events, void (*f)(uint32_t));
int tm_irq(uint8_t output, bool on);
int tm_go(uint8_t output);
int tm_stop(uint8_t output);

#endif
