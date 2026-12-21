/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef FPGA_H
#define FPGA_H

#include "common.h"

void fpga_start(void);
void fpga_resume(void);
void fpga_suspend(void);
void fpga_reset(void);
void fpga_restart_sensors(void);
bool fpga_suspended(void);
void fpga_set_connected(bool on);
void fpga_nudge(void);
void fpga_isr(uint32_t pin);
void fpga_begin(void);
void fpga_step(void);

#endif
