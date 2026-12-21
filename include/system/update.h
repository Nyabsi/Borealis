/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef UPDATE_H
#define UPDATE_H

#include "common.h"

void update_start(uint8_t target);
void update_data(const uint8_t *data, uint32_t n);
void update_finish(uint32_t check);
void update_apply(void);

#endif
