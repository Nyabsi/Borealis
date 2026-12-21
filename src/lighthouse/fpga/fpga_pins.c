/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "fpga_pins.h"
#include "debug.h"
#include "fpga_driver.h"
#include "pins.h"

bool fpga_pin_level(uint16_t bits, bool high)
{
	uint16_t v = 0;
	if (fpga_reg_read(FR_PIN_OUT, &v, 1) &&
	    fpga_reg_write(FR_PIN_OUT, high ? v | bits : v & ~bits))
		return true;

	debug_log("PIN: Error setting FPGA pin level\n");
	return false;
}

bool fpga_pin_read(uint16_t bits)
{
	uint16_t v = 0;
	if (!fpga_reg_read(FR_PIN_IN, &v, 1))
		debug_log("PIN: Error reading pin level\n");
	return v & bits;
}

bool fpga_pin_dir(uint16_t bits, bool output)
{
	uint16_t v = 0;
	if (fpga_reg_read(FR_PIN_OUTPUT, &v, 1) &&
	    fpga_reg_write(FR_PIN_OUTPUT, output ? v | bits : v & ~bits))
		return true;

	debug_log("PIN: Error setting FPGA pin level\n");
	return false;
}

static bool own_pins_set;

bool fpga_pins_ready(void)
{
	return own_pins_set;
}

void fpga_pins_own(void)
{
	own_pins_set = fpga_loaded;
	if (fpga_loaded)
		pins_fpga_setup();
}
