/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef SCHEDULE_TYPES_H
#define SCHEDULE_TYPES_H

#include "common.h"

struct motion {
	int16_t accel[3], temperature, gyro[3];
};

struct item {
	uint16_t time;
	uint32_t asleep;
};

#endif
