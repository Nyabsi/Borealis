/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef SCHEDULE_H
#define SCHEDULE_H

#include "common.h"

void schedule_start(uint8_t sensor_type, bool wanted);
void schedule_set(uint8_t wanted);
uint8_t schedule_mode(void);
void schedule_motion(const void *sample);
bool schedule_send(uint32_t most, bool forced);
bool schedule_waiting(void);
void schedule_apply(uint32_t seconds, uint32_t awake);
void schedule_print(void);

struct order {
	int64_t time;
	uint32_t awake;
	uint32_t unused;
};

bool schedule_order(const struct order *o);
void schedule_start_over_at(int64_t time);
bool schedule_moving(uint32_t ms);
uint16_t schedule_margin(void);
int64_t schedule_valid_from(void);
void schedule_count_panic(void);

#endif
