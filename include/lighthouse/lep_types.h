/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef LEP_TYPES_H
#define LEP_TYPES_H

#include "common.h"

/* channel is the base station, or 0 */
struct pulse {
	uint64_t time;
	uint16_t width;
	uint8_t sensor, channel;
};

/* Lighthouse 2.0 */
struct hit {
	uint64_t time;
	uint32_t a, b;
	uint8_t sensor, flag;
};

#endif
