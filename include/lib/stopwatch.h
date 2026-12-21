/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef STOPWATCH_H
#define STOPWATCH_H

#include "common.h"

/* up to eight */
struct stopwatch {
	uint8_t used;
	uint32_t start, stop, wraps;
};

void stopwatch_init(void);
uint32_t time_ms(void);
struct stopwatch *stopwatch_new(void);
void stopwatch_restart(struct stopwatch *t);
uint64_t stopwatch_us(struct stopwatch *t);
uint64_t stopwatch_ms(struct stopwatch *t);

#endif
