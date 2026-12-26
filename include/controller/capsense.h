/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef CAPSENSE_H
#define CAPSENSE_H

#include "common.h"
#include "board_def.h"

#ifdef BOARD_CAPSENSE

bool capsense_start(void);
void capsense_tick(void);
bool capsense_report(uint8_t out[6]);
void capsense_command(const char *what);
void capsense_save(void);

#else

static inline bool capsense_start(void)
{
	return false;
}

static inline void capsense_tick(void)
{
}

static inline bool capsense_report(uint8_t out[6])
{
	(void)out;
	return false;
}

#endif

#endif
