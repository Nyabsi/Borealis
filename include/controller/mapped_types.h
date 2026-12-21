/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef MAPPED_TYPES_H
#define MAPPED_TYPES_H

#include "common.h"

struct order {
	uint8_t what, n, more[7];
};

#endif
