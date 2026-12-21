/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef HID_DEBUG_H
#define HID_DEBUG_H

#include "common.h"

bool debug_usb_on(void);
void debug_usb_off(void);
bool debug_usb_write(const uint8_t *data, uint32_t n);
bool debug_usb_key(uint8_t *c);

#endif
