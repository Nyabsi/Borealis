/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef BATTERY_H
#define BATTERY_H

#include "common.h"

enum {
	BATTERY_CHARGING = 1,
	BATTERY_NOT_CHARGING = 2,
	BATTERY_DONE = 4,
	BATTERY_LEVEL = 8,
	BATTERY_POWER_GOOD = 0x10,
	BATTERY_POWER_BAD = 0x20,
	BATTERY_HOST = 0x40,
	BATTERY_ADAPTER = 0x80,
	BATTERY_SOURCE_UNKNOWN = 0x100,
	BATTERY_LOW = 0x200,
	BATTERY_FAULT = 0x800,
	BATTERY_ANY = 0xFFF
};

enum {
	CHARGE_NONE,
	CHARGE_SLOW,
	CHARGE_FAST,
	CHARGE_DONE,
	CHARGE_UNKNOWN /* no cable, no answer yet, or not an MP2667 */
};

struct battery {
	bool charger; /* found */
	bool known;   /* the rest is valid */
	bool usb;
	uint8_t charge;
	uint8_t percent;
	uint16_t millivolts;
	float volts;
};

extern struct battery battery;
void battery_check_start(void);
void battery_start(void);
void battery_measured(uint32_t adc);
void battery_disconnect(void);
void battery_print(void);
void battery_tell(void);
bool usb_power(void);
bool battery_low(void);
bool battery_manager_started(void);
bool battery_there(void);
bool battery_on_event(void (*call)(uint32_t), uint32_t which);
void battery_notify(uint32_t what);
extern bool battery_dump;
void battery_begin(void);
void battery_step(void);

#endif
