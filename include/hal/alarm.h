/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef ALARM_H
#define ALARM_H

#include "common.h"

void alarm_start(void (*f)(void));
void alarm_set(uint32_t us);
void alarm_stop(void);
bool alarm_interrupt(void);

#endif
