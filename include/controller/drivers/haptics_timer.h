/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef HAPTICS_TIMER_H
#define HAPTICS_TIMER_H

#include "common.h"

int haptics_timer_pulse(uint32_t us, uint32_t count, uint32_t between_us,
                        uint16_t priority);
int haptics_timer_song(uint8_t which);
bool haptics_timer_idle(void);
int haptics_timer_shutdown(void);

#endif
