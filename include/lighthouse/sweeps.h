/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef SWEEPS_H
#define SWEEPS_H

#include "common.h"

bool sweeps_seen(uint8_t base, uint32_t time, uint32_t period);
bool sweeps_due(uint32_t now, uint32_t lead, uint32_t *next);
void sweeps_drop(uint32_t now, uint32_t turns);
void sweeps_forget(uint8_t base);
void sweeps_clear(void);
void sweeps_still(bool on);
uint32_t sweeps_of(uint8_t base);
uint32_t sweeps_count(void);

#endif
