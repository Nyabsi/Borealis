/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef FPGA_CONFIG_H
#define FPGA_CONFIG_H

#include "common.h"
#include "lep.h"

void fpga_configure(const struct lep_settings *l);
void fpga_routing(void);
void fpga_routing_off(void);
bool fpga_routing_write(const uint8_t *y);
bool fpga_routing_read(uint8_t *y);

#endif
