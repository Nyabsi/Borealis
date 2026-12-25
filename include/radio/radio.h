/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef RADIO_H
#define RADIO_H

#include "common.h"

enum {
	RADIO_CONNECTING = 1,
	RADIO_STOPPED = 2,
	RADIO_CONNECTED = 4,
	RADIO_DISCONNECTED = 8,
	RADIO_PAIRING = 0x10,
	RADIO_PAIRED = 0x20,
	RADIO_MESSAGE = 0x40, /* any message, to wake by */
	RADIO_STATE = 0x3F    /* all but RADIO_MESSAGE */
};

bool radio_start(void);
void radio_resume(void);
void radio_stop(void);
void radio_start_connecting(void);
void radio_pair(void);
bool radio_receive(void);
bool radio_pairing(void);
bool radio_pairing_armed(void);
void radio_arm_pairing(bool on);
bool radio_connected(void);
bool radio_preferred(void);
bool radio_ready(void);
void radio_usb_took_over(void);
void radio_usb_gone(void);
uint32_t radio_version(void);
uint32_t radio_ask_version(void);
uint64_t radio_ask_id(void);
void radio_restarting(void);
bool radio_forget(void);
void radio_disconnect(void);
void radio_setting(const uint8_t data[24]);
void radio_sleep(void);
void radio_wake_pin(bool on);
void radio_stop_connecting(void);
void radio_switch_off(void);
bool radio_listen(void (*f)(uint32_t), uint32_t events);
bool radio_unlisten(void (*f)(uint32_t), uint32_t events);
void radio_router_event(uint32_t e);
void radio_route_event(uint32_t e);
void radio_received(const uint8_t *m, uint32_t n);
bool radio_reset(void);
bool radio_enabled(void);
void radio_set_waiting(void);
bool radio_link_ready(void);
bool radio_takes(uint8_t kind, bool ask);

#endif
