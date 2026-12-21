/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef USERDATA_TYPES_H
#define USERDATA_TYPES_H

#include "common.h"

struct entry {
	uint32_t crc, data, size;
	uint16_t name, name_size;
};

#endif
