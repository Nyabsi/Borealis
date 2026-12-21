/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef VRC_H
#define VRC_H

#include "common.h"

/* for vrc_read() */
enum {
	READ_BUTTONS = 0x01,
	READ_TRIGGER = 0x02,
	READ_STICK_X = 0x04,
	READ_STICK_Y = 0x08,
	READ_SQUEEZE = 0x10,
	READ_GRIP = 0x20,
	READ_PAD = 0x40,
	READ_CAPSENSE = 0x80,
	READ_MAPPED = 0x100
};

/* for vrc_update_state() */
enum {
	UPDATE_OK,
	UPDATE_FAILED,
	UPDATE_BUSY
};

enum {
	CONTROLLER_BUTTONS = 1,
	CONTROLLER_BATTERY = 4,
	CONTROLLER_FULL = 7, /* with stick, fingers and force */
	CONTROLLER_MAPPED = 9
};

void vrc_update_answer(uint16_t status);
void vrc_start(void);
void vrc_suspend(void);
void vrc_resume(void);
void vrc_battery(uint16_t millivolts, uint8_t level);
void vrc_song(uint8_t which);
void vrc_set(const uint8_t *m, uint32_t n, bool radio);
void vrc_get(uint8_t id, uint8_t out[64]);
bool vrc_accepting(void);
bool vrc_suspended(void);
void vrc_update_state(uint8_t s);
uint8_t vrc_update_status(void);
void vrc_read(uint32_t what);
void vrc_pad(void);
void vrc_capsense(void);
void vrc_report_due(void);
void vrc_accept(bool on);
bool vrc_reset(void);
void vrc_begin(void);
void vrc_step(void);

#endif
