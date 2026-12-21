/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef SOB_TYPES_H
#define SOB_TYPES_H

#include "common.h"

/* A beam carries one of 32 known bit sequences. Where in it a flash's bits are says how far
 * the base station had turned. */
struct base {
	uint8_t flags;
	uint8_t hits;
	int16_t phase;
	const struct channel *channel; /* 0 for none */
	float period, period_error;
	int64_t sync;           /* when its turn began */
	int64_t next;           /* when the turn now collected began */
	int64_t due;            /* when to add that up */
	float rate, rate_error; /* its clock against the FPGA's */
	int32_t first_pos, last_pos;
	int64_t first_time, last_time;
	float hit_rate;
	uint32_t total, locked, pad; /* locked counts turns in a row */
};

/* a flash of light on one sensor */
struct pulse {
	uint8_t flags;
	uint8_t sensor, kind;
	int8_t base;
	int16_t phase;
	uint16_t width;
	int64_t time;
	int64_t a_time, b_time; /* a and b are bits from its start and end */
	uint32_t a_data, a_mask, b_data, b_mask;
	int64_t ref;
	int32_t pos, sync;
};

struct hit {
	int64_t time;
	uint32_t data, mask;
	uint8_t sensor, end, pad[6];
};

struct extra {
	int64_t time;
	uint32_t data, mask;
	int16_t n;
	uint8_t errors, pad[5];
};

#endif
