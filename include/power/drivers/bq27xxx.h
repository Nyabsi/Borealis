/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 *	YusufOzmen01 <yusufmarquina@gmail.com>
 */

#ifndef BQ27XXX_H
#define BQ27XXX_H

#include "common.h"

#define BQ27_RESET 0x0A     /* for bq27_tell() */
#define BQ27_SET_MOST 0x180 /* bytes of a stored set */

/* types */
enum {
	NO_GAUGE,
	BQ27421,
	BQ27520
};

/* blocks of the data store with a set of settings */
enum {
	LDS_GAUGE = 0x10,
	LDS_GAUGE_LAST = 0x13
};

bool bq27_start(void);
bool bq27_ok(void);
bool bq27_percent_known(void);
void bq27_set_ok(bool ok);
uint8_t bq27_type(void);
uint8_t bq27_read(uint8_t reg, void *to, uint32_t n);
uint8_t bq27_write(uint8_t reg, const void *from, uint32_t n);
uint16_t bq27_command(uint32_t i);
uint16_t bq27_control(uint32_t i);
uint8_t bq27_tell(uint32_t i);
uint16_t bq27_temperature(void);
uint16_t bq27_millivolts(void);
uint16_t bq27_flags(void);
uint16_t bq27_remaining_mah(void);
uint16_t bq27_average_ma(void);
uint16_t bq27_percent(void);
uint16_t bq27_inside_temp(void);
uint16_t bq27_cycles(void);
uint16_t bq27_status(void);
uint16_t bq27_firmware(void);
bool bq27_low(uint16_t flags);
void bq27_report(uint16_t out[30]);
void bq27_print(void);
const char *bq27_type_name(uint32_t type);
bool bq27_set_bad(const uint8_t *set);

#endif
