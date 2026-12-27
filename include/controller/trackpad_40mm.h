/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef TRACKPAD_40MM_H
#define TRACKPAD_40MM_H

#include "common.h"

struct pad40_filter {
	int16_t last;
	int32_t rate;
};

struct pad40 {
	bool deep, touched, gathering;
	uint8_t frames, count, third;
	uint32_t gathered, changed;
	int32_t z_on, z_off, noise, peak;
	int16_t range[4];  /* x from, x to, y from, y to */
	int16_t base[64];  /* the untouched pad */
	uint16_t lift[64]; /* added to a cell before the peak is taken */
	int32_t sum[64], rows[8], cols[8];
	struct pad40_filter fx, fy;
};

#endif
