/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef TIMER_MANAGER_TYPES_H
#define TIMER_MANAGER_TYPES_H

#include "common.h"

struct timer_entry {
	uint8_t channel, priority, pin_a, pin_b, mode;
};

/* outputs are numbered channel * 2, plus 1 for B; A and B share the clock and the period */
struct output {
	bool running;
	void (*f)(uint32_t);
	uint8_t events;
	bool irq;
	float duty;
};

struct channel {
	struct output a, b;
	bool set_up;
};

#endif
