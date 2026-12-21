/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef DEBUG_TEXT_TYPES_H
#define DEBUG_TEXT_TYPES_H

#include "common.h"

#define KEPT_SIZE 0x1fa4

struct kept {
	uint32_t magic;
	uint8_t version, in_use;
	uint16_t size, write, read[4];
	uint8_t spare[0x5c - 0x12];
	char text[KEPT_SIZE];
};

#endif
