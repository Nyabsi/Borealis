/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef RADIO_PINS_H
#define RADIO_PINS_H

#include "common.h"

enum {
	RP_DIRECTION = 0, /* 1 out, 2 in */
	RP_PULL = 3,      /* 0 none, 1 up, 2 down */
	RP_LEVEL = 9,
	RP_SENSE = 0x0C, /* 1 falling, 2 rising, 3 both */
	RP_CHANGED = 0x14,
	RP_ANALOG_START = 0x1E,
	RP_ANALOG_CHANNEL = 0x21,
	RP_ANALOG_READ = 0x28,
	RP_ANALOG_READINGS = 0x29
};

void radio_analog(uint32_t channels);
void radio_analog_channel(uint16_t channel, uint8_t pin, uint32_t settle_us);
void radio_pin(uint8_t what, uint8_t n, uint8_t value);
void radio_pin_sense(uint8_t n, uint8_t sense, bool on);
void radio_pins_offered(uint8_t v);
void radio_pins_unknown(void);

#endif
