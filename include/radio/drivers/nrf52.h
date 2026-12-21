/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef NRF52_H
#define NRF52_H

#include "common.h"

#define NRF52_MOST 0x70 /* the longest message */

enum {
	NRF_DTM_START = 0x20, /* direct test mode */
	NRF_UPDATE_END_TEST = 0x21,
	NRF_DTM_COMMAND = 0x22,
	NRF_REPORT = 0x50,
	NRF_BUTTONS = 0x51,
	NRF_CONNECT = 0x52,
	NRF_DISCONNECT = 0x53,
	NRF_PAIR = 0x54,
	NRF_BATTERY = 0x56,
	NRF_VERSION = 0x58,
	NRF_UPDATE_START = 0x59,
	NRF_UPDATE_DATA = 0x5A,
	NRF_UPDATE_END = 0x5B,
	NRF_RESET = 0x5C,
	NRF_TEST_MODE = 0x5E,
	NRF_TEST_RECEIVE = 0x5F,
	NRF_TEST_SEND = 0x60,
	NRF_TEST_CARRIER = 0x61,
	NRF_TEST_STOP = 0x62,
	NRF_ID = 0x63,
	NRF_DOZE = 0x64,
	NRF_TEST_SIGNAL = 0x65, /* signal strength */
	NRF_POWER = 0x66,
	NRF_SET_EXTRA = 0x6C,
	NRF_STOP_PAIRING = 0x6D,
	NRF_CONTROLLER = 0x6E, /* buttons, stick, fingers and force */
	NRF_FORGET = 0x6F,
	NRF_MOTION = 0x70,
	NRF_PULSES = 0x71,
	NRF_HITS = 0x72,
	NRF_FOUND = 0x73,
	NRF_PASS_ON = 0x74, /* a report as it is */
	NRF_MAX_REPORT = 0x75,
	NRF_EXTENSIONS = 0x81,
	NRF_EXTENSIONS_FOUND = 0x82,
	NRF_PINS = 0x83,
	NRF_PINS_REPORT = 0x84,
	NRF_TEST_BURST = 0x90,
	NRF_SETTING = 0xA0
};

bool nrf52_send(uint8_t what, const void *data, uint32_t n);
bool nrf52_receive(uint8_t *in);
bool nrf52_listening(void);
void nrf52_set_listening(bool on);
void nrf52_set_extra(bool on);

#endif
