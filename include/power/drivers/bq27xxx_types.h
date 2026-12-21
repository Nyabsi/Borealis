/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef BQ27XXX_TYPES_H
#define BQ27XXX_TYPES_H

#include "common.h"

struct chip {
	uint8_t type; /* BQ27421 or BQ27520 */
	const char *name;
	const uint16_t *commands, *controls;
};

#endif
