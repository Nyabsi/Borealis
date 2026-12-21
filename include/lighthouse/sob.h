/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef SOB_H
#define SOB_H

#include "common.h"

void sob_start(uint8_t sensor);
void sob_reset(void);
void sob_set_raw(bool on);
void sob_hit(uint64_t time, uint32_t data, uint32_t mask, uint8_t sensor,
             uint8_t end);
void sob_pulse(uint64_t time, uint32_t width, uint8_t sensor, uint8_t kind);
void sob_begin(void);
void sob_step(void);
void sob_search_begin(void);
void sob_search_step(void);
bool sob_steady(void);
bool sob_hungry(void);

#endif
