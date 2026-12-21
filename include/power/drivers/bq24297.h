/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef BQ24297_H
#define BQ24297_H

#include "common.h"

/* from bq24_vbus() */
enum {
	VBUS_UNKNOWN,
	VBUS_HOST,
	VBUS_ADAPTER,
	VBUS_OTG,
	VBUS_ERROR,
	VBUS_NOT_READ
};

/* from bq24_charge_state() */
enum {
	BQ24_NOT_CHARGING,
	BQ24_PRE_CHARGING,
	BQ24_FAST_CHARGING,
	BQ24_CHARGE_DONE,
	BQ24_CHARGE_ERROR,
	BQ24_CHARGE_NOT_READ
};

/* faults */
enum {
	BQ24_WATCHDOG_FAULT = 0x80,
	BQ24_CHARGE_FAULT = 0x30, /* either bit */
	BQ24_INPUT_FAULT = 0x10
};

bool bq24_start(void);
bool bq24_ok(void);
void bq24_report(uint8_t out[58]);
uint8_t bq24_vbus(uint8_t *out);
uint8_t bq24_charge_state(uint8_t *out);
void bq24_power_bad(uint8_t *out);
void bq24_faults(uint8_t *out);
uint8_t bq24_input_limit_code(uint8_t *out);
uint16_t bq24_input_limit_ma(int code);
uint8_t bq24_fast_ma(uint32_t *out);
uint8_t bq24_irq_battery_fault(uint32_t x);
uint8_t bq24_irq_charge_fault(uint32_t x);
uint8_t bq24_detect(void);
uint8_t bq24_batfet_off(uint32_t x);
uint8_t bq24_recharge(uint32_t x);
uint8_t bq24_set_watchdog(uint32_t x);
uint8_t bq24_kick(void);
uint8_t bq24_set_charge_mv(uint32_t mv);
uint8_t bq24_hiz(uint32_t x);
uint8_t bq24_set_fast_ma(int32_t ma);
uint8_t bq24_set_input_ma(uint32_t ma);
uint8_t bq24_set_sys_min_mv(uint32_t mv);
uint8_t bq24_set_term_ma(uint32_t ma);
const char *bq24_vbus_name(uint32_t s);
const char *bq24_charge_name(uint32_t s);
void bq24_print_vbus(uint32_t s);

#endif
