/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef EVENTLOG_H
#define EVENTLOG_H

#include "common.h"

enum {
	LOG_BOARD = 0,
	LOG_VERSION = 2,
	LOG_RADIO_VERSION = 3,
	LOG_FAILED_CHECK = 4,
	LOG_RESTART = 6,
	LOG_DEBUG_ON = 7,
	LOG_UPDATE_STARTED = 8,
	LOG_UPDATE_RECEIVED = 9,
	LOG_UPDATE_APPLIED = 10,
	LOG_SETTINGS_SAVED = 11,
	LOG_PAIRING_STARTED = 12,
	LOG_PAIRED = 13,
	LOG_PAIRING_GIVEN_UP = 14,
	LOG_ON_10_MINUTES = 15,
	LOG_ON_30_MINUTES = 16,
	LOG_ON_HOUR = 17,
	LOG_ON_4_MORE_HOURS = 18,
	LOG_SWITCHING_OFF = 19,
	LOG_ERASED = 20,
	LOG_GAUGE_SETTINGS = 0x16
};

void log_start(void);
void log_event(uint8_t code);
void log_restart(uint8_t note);
void log_radio_version(uint32_t v);
uint8_t log_read(uint8_t *to, uint16_t from);
void log_erase(void);
void log_failed_check(const char *file, uint16_t line);
void log_update(uint8_t step, uint8_t target, uint8_t ok);
void log_gauge_settings(bool from_store, bool none_stored, bool good);

#endif
