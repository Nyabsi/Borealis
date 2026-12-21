/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef SCHEDULE_TDM_TYPES_H
#define SCHEDULE_TDM_TYPES_H

#include "common.h"

/* the sync flashes of one round */
struct cluster {
	int64_t first, flash[4];
	uint8_t full;
	uint32_t awake;
};

#endif
