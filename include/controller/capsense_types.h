/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef CAPSENSE_TYPES_H
#define CAPSENSE_TYPES_H

#include "common.h"

#define FINGERS 4

struct config {
	const float *gain;      /* counts-to-level gain per electrode */
	uint64_t mask[FINGERS]; /* each finger's electrodes, unless learnt */
	uint8_t watched[3];     /* electrodes a release is detected on */
	uint8_t filter_n;       /* newest samples averaged for the level */
	bool kmeans;            /* learn the masks */
	bool fit;               /* fingers by rows, ranges from plateaus */
	float width[FINGERS];   /* hysteresis band of the curl */
	float power[FINGERS];   /* exponent of the response curve */
	float release[3];       /* release detection thresholds */
	float full_level, level_power; /* confidence = (level / full) ^ power */
	uint8_t curl_filter_n[FINGERS]; /* curls averaged; 1 for no filter */
};

struct chip {
	uint8_t dev;              /* cirque.c's number for it */
	const uint8_t (*scan)[6]; /* two registers and four electrodes a step */
	uint8_t steps;
	volatile uint8_t done, failed; /* scans answered, and of those failed */
	uint8_t *list[2];  /* double-buffered requests out and counts back */
	int16_t *raw;      /* ADC counts */
	int16_t *baseline; /* counts with no hand present */
	int16_t *delta;    /* raw - baseline */
};

#endif
