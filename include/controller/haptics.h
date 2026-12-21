/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef HAPTICS_H
#define HAPTICS_H

#include "common.h"

enum {
	SONG_ON,
	SONG_OFF,
	SONG_PAIRING,
	SONG_CALIBRATED,
	SONG_SAVED
};

void haptics_start(void);
void haptics_song(uint8_t which);
bool haptics_started(void);
bool haptics_idle(void);
int haptics_shutdown(void);
int haptics_pulse(uint32_t us, uint32_t count, uint32_t between_us,
                  uint16_t priority);

#endif
