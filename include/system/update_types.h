/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef UPDATE_TYPES_H
#define UPDATE_TYPES_H

#include "common.h"

/* an update's last 56 bytes */
struct footer {
	uint32_t magic, target, length, crc, build;
	char date[20], hash[12];
	uint32_t own_crc;
};

#endif
