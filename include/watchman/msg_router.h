/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef MSG_ROUTER_H
#define MSG_ROUTER_H

#include "common.h"

enum {
	ROUTE_USB = 1,
	ROUTE_RADIO = 2,
	ROUTE_NONE = 8
};

enum {
	ROUTE_CHANGED = 1
};

enum {
	MSG_MOTION = 0,
	MSG_OPTICAL = 1,
	MSG_CONTROLLER = 2
};

uint8_t msg_route(void);
uint8_t msg_route_of(uint8_t ch);
void msg_set_route(uint8_t r);
bool msg_route_listen(void (*f)(uint32_t), uint32_t events);
void msg_router_start(void);
void msg_route_event(uint32_t e);
bool usb_available(void);
bool msg_ready(unsigned channel);
void msg_send(unsigned channel, const void *data, uint32_t n);
void msg_flow_on(void);
bool msg_streaming(void);

#endif
