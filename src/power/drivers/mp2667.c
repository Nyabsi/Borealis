/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "mp2667.h"
#include "buttons.h"
#include "debug.h"
#include "i2c.h"
#include "pins.h"
#include "FreeRTOS.h"
#include "task.h"

#define MP2667 0x09

#define INPUT_LIMIT_CODE 7     /* 993 mA, the most under 1000 */
#define CHARGE_CODE (450 / 33) /* 450 mA */
#define CONTROL_RESET 0x80
#define MISC_BATTERY_OFF 0x20

enum {
	INPUT = 0,
	CONTROL = 1,
	CURRENT = 2,
	MISC = 6,
	STATUS = 7
};

static bool change(uint8_t reg, uint8_t clear, uint8_t set)
{
	uint8_t v;
	return i2c_read(MP2667, reg, &v) &&
	       i2c_write(MP2667, reg, (v & ~clear) | set);
}

bool mp2667_there(void)
{
	uint8_t v;

	for (int tries = 3; tries > 0; tries--)
		if (i2c_read(MP2667, STATUS, &v))
			return true;
	return false;
}

bool mp2667_setup(void)
{
	uint8_t v;

	if (!i2c_read(MP2667, STATUS, &v))
		return false;

	buttons_ignore_system(true);
	/* the charger is signalled on the button's wire */
	pin_hold_low(PIN_BUTTON, true);
	vTaskDelay(700 + 1);
	pin_hold_low(PIN_BUTTON, false);
	vTaskDelay(20); /* until the pin's filter sees it let go */
	buttons_ignore_system(false);

	change(CONTROL, 0, CONTROL_RESET);
	v = 0;
	i2c_read(MP2667, INPUT, &v);
	v = (v & ~0x07) | INPUT_LIMIT_CODE;
	i2c_write(MP2667, INPUT, v);
	/* the top three bits come from INPUT, not CURRENT */
	i2c_write(MP2667, CURRENT, (v & 0xE0) | CHARGE_CODE);
	change(MISC, 0x08, 0);

	return true;
}

bool mp2667_status(uint8_t *state)
{
	uint8_t v = 0;
	if (!i2c_read(MP2667, STATUS, &v))
		return false;

	*state = (v >> 3) & 3;
	return true;
}

void mp2667_battery_off(void)
{
	/* kept while off, with both switches open no cable could start us */
	mp2667_hiz(false);
	change(MISC, 0, MISC_BATTERY_OFF);
}

void mp2667_charge(bool on)
{
	change(CONTROL, 0x08, on ? 0 : 0x08);
}

void mp2667_hiz(bool on)
{
	change(INPUT, 0x80, on ? 0x80 : 0);
}

void mp2667_print_state(void)
{
	static const char *const states[] = { "No Chg\n", "Pre Chg\n", "Chg\n",
	                                      "Chg Done\n" };
	uint8_t v = 0;
	i2c_read(MP2667, STATUS, &v);
	debug_log("%s", states[(v >> 3) & 3]);
}

void mp2667_print_registers(void)
{
	for (uint8_t r = 0; r <= 8; r++) {
		uint8_t v = 0;

		i2c_read(MP2667, r, &v);
		debug_log("0x0%X: %X\n", r, v);
	}
}
