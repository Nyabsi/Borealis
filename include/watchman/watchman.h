/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef WATCHMAN_H
#define WATCHMAN_H

#include "common.h"

enum {
	WM_IMU_RANGES = 0x01,
	WM_STATUS = 0x03,
	WM_LIGHTHOUSE = 0x04,
	WM_VERSION = 0x05, /* written, a keepalive */
	WM_START_PAIRING = 0x06,
	WM_OPTICAL_REPORTS = 0x07,
	WM_FLASH_SIZE = 0x08, /* written, where to read from */
	WM_FLASH_PIECE = 0x09,
	WM_FPGA_WRITE = 0x0A,
	WM_FPGA_READ = 0x0B,
	WM_FPGA_SYNC_INPUT = 0x0C,
	WM_SCHEDULE = 0x0D,
	WM_CONFIG_START = 0x10,
	WM_CONFIG_PIECE = 0x11,
	WM_DEBUG = 0x12,
	WM_VERSION_LONG = 0x13,
	WM_COMMAND = 0x16,
	WM_MOTION = 0x20,
	WM_TEXT = 0x21, /* written, keys for the console */
	WM_TEXT_WHERE = 0x22,
	WM_MAPPED = 0x23,
	WM_EVENTS = 0x24,
	WM_FACTORY = 0x75
};

struct request {
	uint8_t id, iface, get, len, data[64];
	bool radio;
};

/* as iface, things for the main task to do */
enum {
	WM_FROM_RADIO = 0x40,
	WM_PAIR,
	WM_RADIO_OFF,
	WM_SUSPEND,
	WM_RESUME,
	WM_NEXT_PIECE
};

/* for watchman_ask_isr() */
enum {
	ASK_PAIR,
	ASK_RADIO_OFF
};

bool watchman_pass_on(const struct request *r);
void watchman_answer(const struct request *r);
bool watchman_get_piece(void);
void watchman_make_queue(void);
void watchman_handle(void);
void watchman_prepare(void);
void watchman_radio_isr(uint8_t pin);
void watchman_ask_to_pair(uint32_t arg);
void watchman_request_from_radio(const uint8_t *m, uint32_t n);
void watchman_ask_isr(uint8_t what);
void watchman_tell(bool resume);

#endif
