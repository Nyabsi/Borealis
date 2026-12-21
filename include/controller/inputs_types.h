/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef INPUTS_TYPES_H
#define INPUTS_TYPES_H

#include "common.h"

/* a range that learns its ends */
struct range {
	float rate; /* how fast smooth follows the reading */
	float smooth;
	float low, high;           /* the ends */
	uint8_t reversed, pad0[3]; /* never set */
	float dead_low, dead_high; /* percent of the range that is its end */
	float low_to, low_rate;    /* low creeps back to low_to, rate 0 */
	float high_to, high_rate;  /* the same for high */
	float off_at, on_by;
	uint8_t on, pad1[3];
	float raw;
	uint8_t low_follows, high_follows; /* ends move out to the reading */
	uint8_t pad2[2];
};

#endif
