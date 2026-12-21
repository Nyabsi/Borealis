/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef STORED_CONFIG_H
#define STORED_CONFIG_H

#include "common.h"

bool stored_config_start(void);
bool stored_config_open(void);
void stored_config_close(void);
void stored_config_report(uint8_t id, uint8_t out[63]);
void stored_config_set(uint8_t id, const uint8_t *data, uint8_t n);

#endif
