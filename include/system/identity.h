/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef IDENTITY_H
#define IDENTITY_H

#include "common.h"

extern uint8_t identity_serial[13];
uint32_t identity_serial_number(void);
uint32_t identity_firmware_version(void);
void identity_read(void);
uint32_t identity_hwid(void);
uint8_t identity_vendor_data(uint8_t *to, uint32_t n, uint32_t from);
void identity_signature_erase(void);
uint8_t identity_version_report(uint8_t *d, uint8_t id);

#endif
