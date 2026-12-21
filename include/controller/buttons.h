/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef BUTTONS_H
#define BUTTONS_H

#include "common.h"

enum {
	BUTTON_TRIGGER = 1,
	BUTTON_SYSTEM = 3,
	BUTTON_PAIR = 5,
	BUTTON_PAIR_WITH = 6 /* if set, held together with BUTTON_PAIR */
};

#define BUTTON_NONE 0xFF

enum {
	EDGE_PRESS = 1,
	EDGE_RELEASE = 2
};

void buttons_ignore_system(bool on);
void buttons_isr(uint8_t pin);
void buttons_irqs(void);

void buttons_start(void);
void buttons_look(void);
uint8_t button_for(uint8_t function);
uint8_t button_pin(uint8_t button);
bool button_pressed(uint8_t button);
void button_listen(void (*f)(uint8_t, uint8_t), uint8_t button, uint8_t edges);

#endif
