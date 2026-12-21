/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef TICKS_H
#define TICKS_H

#include "common.h"

void ticks_start(void);
void tick_after(void (*f)(uint32_t), uint32_t ms, bool once, uint32_t arg);
void tick_cancel(void (*f)(uint32_t), uint32_t arg);

#endif
