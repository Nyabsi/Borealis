/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef CONFIG_TYPES_H
#define CONFIG_TYPES_H

#include "common.h"

struct entry {
	uint32_t hash;
	uint16_t name_len, type;
	uint32_t size;
};

#endif
