/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef MP2667_H
#define MP2667_H

#include "common.h"

bool mp2667_there(void);
bool mp2667_setup(void);
bool mp2667_status(uint8_t *state);
void mp2667_battery_off(void);
void mp2667_charge(bool on);
void mp2667_hiz(bool on);
void mp2667_print_state(void);
void mp2667_print_registers(void);

#endif
