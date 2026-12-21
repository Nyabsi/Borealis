/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef USB_MANAGER_H
#define USB_MANAGER_H

#include "common.h"

enum {
	USB_PLUGGED = 2,
	USB_UNPLUGGED = 4,
	USB_SUSPENDED = 8,
	USB_RESUMED = 0x10,
	USB_CONFIGURED = 0x80,
	USB_ABORTED = 0x100,
	USB_FLOW_ON = 0x200, /* the PC asked for something */
	USB_OFF = 0x400,
	USB_ANY = 0x7FF
};

void usb_init(void);
void usb_start(void);
void usb_start_if_pc(void);
void usb_stop(void);
void usb_event(uint32_t e);
void usb_cable_isr(uint8_t pin);
bool usb_listen(void (*f)(uint32_t), uint32_t events);
bool usb_host(void);
bool usb_debug_is_on(void);
void usb_debug_switch(bool on);
void usb_drop_stale_connection(void);
void usb_reply(uint8_t iface, uint8_t id, const uint8_t *d, uint8_t len);
bool usb_ep_ready(unsigned channel);
void usb_ep_send(unsigned channel, const void *data, uint32_t n);

#endif
