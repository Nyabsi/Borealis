/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef HAPTICS_TIMER_TYPES_H
#define HAPTICS_TIMER_TYPES_H

#include "common.h"

struct note {
	uint8_t octave, note;
	uint16_t pad;
	uint32_t ms;
	float hz;
};

struct song {
	uint8_t notes;
	const struct note *note;
};

#endif
