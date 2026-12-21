/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef INPUTS_H
#define INPUTS_H

#include "common.h"

/* functions, for board_place() */
enum {
	F_GRIP = 0,
	F_SQUEEZE = 1,
	F_TRIGGER = 2,
	F_STICK_X = 4,
	F_STICK_Y = 5,
	F_HAPTICS_OUT = 8, /* a timer output */
	F_FPGA_PIN_4 = 17,
	F_FPGA_POWER = 24,
	F_FPGA_DEMOD = 26,
	F_FPGA_RESET = 27,
	F_HAPTICS = 29,
	F_HAPTICS_SIGNAL = 30, /* the pin of the "gpio" haptics driver */
	F_FPGA_DONE = 32,
	F_FPGA_CRESET = 33,
	F_IMU = 34,
	F_SYSTEM_BUTTON = 57,
	F_CABLE = 62,
	F_CAPSENSE_PAD = 68, /* the capacitive sensing chips' SPI devices */
	F_CAPSENSE_GRIP = 69,
	F_TRACKPAD = 70
};

uint32_t inputs_start(void);
void inputs_tick(void);
uint8_t inputs_report(uint32_t pressed, bool anyway, uint8_t *r);
int8_t board_place(uint8_t function);
void board_place_remove(uint8_t function);
void inputs_pad(const uint8_t v[8]);
void inputs_fingers(const uint8_t v[6]);
bool inputs_mapped(void);

#endif
