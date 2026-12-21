/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef VRC_TYPES_H
#define VRC_TYPES_H

#include "common.h"

struct event {
	uint16_t type, millivolts;
	uint8_t level;
	bool radio;
	uint8_t data[66];
};

#endif
