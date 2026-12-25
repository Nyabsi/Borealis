/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef BATTERY_TI_H
#define BATTERY_TI_H

#include "common.h"

struct battery_manager {
	void (*start)(void);
	bool (*wait)(uint32_t ms);
	bool (*on)(void);
	void (*stop)(void);
	uint8_t (*percent)(uint8_t *);
	uint16_t (*available_ma)(void);
	bool (*low)(void), (*critical)(void), (*done)(void);
	void (*look)(void);
	bool (*power_good)(void), (*detected)(void), (*adapter)(void),
		(*host)(void), (*gave_up)(void);
	uint16_t (*mv)(void);
	int16_t (*celsius)(void);
};

extern const struct battery_manager battery_ti_manager;
void battery_ti_start(void);
bool battery_ti_setup(void);
bool battery_ti_on(void);
void battery_ti_stop(void);
void battery_ti_irq(uint8_t pin);
void battery_ti_event(uint16_t what);
uint16_t battery_ti_mv(void);
bool battery_ti_detected(void);
uint8_t battery_ti_percent(uint8_t *percent);
bool battery_ti_low(void);
bool battery_ti_critical(void);
bool battery_ti_done(void);
bool battery_ti_power_good(void);
bool battery_ti_adapter(void);
bool battery_ti_host(void);
bool battery_ti_gave_up(void);
int16_t battery_ti_celsius(void);
void battery_ti_look(void);
bool battery_ti_wait(uint32_t ms);
bool battery_ti_started(void);
uint16_t battery_ti_available_ma(void);
void battery_ti_usb_event(uint32_t e);
void battery_ti_usb_ready(void);
void battery_ti_sync(void);
bool battery_ti_shut_down(void);
void battery_ti_console(int argc, char **argv);

void battery_ti_begin(void);
void battery_ti_step(void);

#endif
