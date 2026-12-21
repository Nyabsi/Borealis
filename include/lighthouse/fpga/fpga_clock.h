/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef FPGA_CLOCK_H
#define FPGA_CLOCK_H

#include "common.h"

void fpga_clock_mark(void);
void fpga_clock_set(uint32_t t);
uint32_t fpga_clock_now(void);
bool fpga_clock_good(void);

#endif
