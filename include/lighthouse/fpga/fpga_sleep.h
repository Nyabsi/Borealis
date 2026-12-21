/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef FPGA_SLEEP_H
#define FPGA_SLEEP_H

#include "common.h"

#define FPGA_SLEEPS_FROM 0x218

bool fpga_can_sleep(uint8_t sensor);
bool fpga_sleep(uint32_t time, uint32_t asleep);

#endif
