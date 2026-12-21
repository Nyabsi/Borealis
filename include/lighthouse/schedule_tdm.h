/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef SCHEDULE_TDM_H
#define SCHEDULE_TDM_H

#include "common.h"

void schedule_tdm_reset(void);
void schedule_tdm_on(bool on);
void schedule_pulse(int64_t time, uint32_t width, uint8_t sensor);

#endif
