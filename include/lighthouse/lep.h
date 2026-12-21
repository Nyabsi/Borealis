/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef LEP_H
#define LEP_H

#include "common.h"

/* kinds of light sensor, the setting "sensor_variant" */
enum {
	SENSOR_TS4231 = 6,
	SENSOR_KILO = 8,
	SENSOR_TS4631 = 9,
	SENSOR_KILO_2_LP = 10,
	SENSOR_SFH5750 = 11
};

enum {
	OPTICAL_PULSES = 0x21,
	OPTICAL_PULSES_LONG = 0x25, /* nine pulses, not seven */
	OPTICAL_HITS = 0x27,
	OPTICAL_FOUND = 0x28
};

#define OPTICAL_HITS_MISSED 0x35 /* where OPTICAL_HITS has how many were */

struct lep_settings {
	uint8_t variant, pulse_begin, pulse_end;
	bool edge_is_end, active_high;
	uint32_t enable, env_on_a;
	uint16_t bwd;
};

void lep_start(void);
void lep_poll(void);
void lep_set_reports(uint8_t v);
void lep_resume(void);
void lep_suspend(void);
void lep_edges(uint64_t time, uint32_t bits, uint32_t mask, uint8_t other,
               bool reset);
void lep_found(uint64_t time, uint32_t width, bool slow, uint8_t sensor,
               uint8_t channel, bool turn);
void lep_conflict(uint8_t channel);
void lep_sync_detect(bool on);
bool lep_sync_detecting(void);
void lep_demod(uint64_t time, uint32_t a, uint32_t b, uint8_t sensor,
               uint8_t flag);
void lep_print(void);
uint32_t lep_overflows(void);

#endif
