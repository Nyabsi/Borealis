/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef POWER_H
#define POWER_H

#include "common.h"

enum {
	POWER_ON,
	POWER_STANDBY,
	POWER_SLEEP,
	POWER_CHARGING,
	POWER_OFF,
	POWER_INIT /* not decided yet */
};

enum {
	POWER_CHANGED = 1
};

bool power_light_allowed(void);
uint8_t power_state(void);
void power_request(uint8_t state);
void power_check_route(void);
void power_usb_event(uint32_t e);
bool power_button_pressed(void);
void power_create(void);
bool power_listen(void (*f)(uint32_t), uint32_t events);
void power_begin(void);
void power_step(void);

#endif
