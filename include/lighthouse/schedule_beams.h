/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef SCHEDULE_BEAMS_H
#define SCHEDULE_BEAMS_H

#include "common.h"

#define BEAMS_OFF 0
#define BEAMS_ON 1
#define BEAMS_TEST 2

/*
 * A board's sensors by FPGA channel, the four groups that take turns as
 * lookouts and the smaller ones for while it lies still, ended by a 0.
 */
struct beams {
	uint32_t sensors, lookouts[4], still[12];
};

void schedule_beams_start(uint8_t sensor_type);
void schedule_beams_set(uint8_t wanted);
void schedule_beams_step(void);
void schedule_beams_flash(uint8_t base, uint8_t sensor, int64_t time,
                          uint32_t period);
void schedule_beams_stray(void);
void schedule_beams_forget(uint8_t base);
void schedule_beams_print(void);

#endif
