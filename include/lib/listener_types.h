/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef LISTENER_TYPES_H
#define LISTENER_TYPES_H

#include "common.h"

struct list {
	void (*f[8])(uint32_t);
	uint32_t events[8];
	uint8_t taken;
};

#endif
