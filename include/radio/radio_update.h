/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef RADIO_UPDATE_H
#define RADIO_UPDATE_H

#include "common.h"

extern volatile bool radio_poked;
bool radio_update_begin(void);
bool radio_update_data(const uint8_t *d, uint32_t n);
bool radio_update_end(const void *digest, bool test);
uint32_t radio_update_status(void);
void radio_update_answered(uint8_t what, uint16_t status);

#endif
