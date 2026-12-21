/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef SHELL_H
#define SHELL_H

#include "common.h"

bool shell_type(const uint8_t *text, uint32_t n);
void shell_start(void);
void shell_wake(uint32_t bits);
void shell_begin(void);
void shell_step(void);

#endif
