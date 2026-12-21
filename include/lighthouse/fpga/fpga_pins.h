/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef FPGA_PINS_H
#define FPGA_PINS_H

#include "common.h"

bool fpga_pin_level(uint16_t bits, bool high);
bool fpga_pin_read(uint16_t bits);
bool fpga_pin_dir(uint16_t bits, bool output);
bool fpga_pins_ready(void);
void fpga_pins_own(void);

#endif
