/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef FPGA_LOAD_H
#define FPGA_LOAD_H

#include "common.h"

/* the version of our changes in the loaded design, 0 without them */
extern uint16_t fpga_design;

bool fpga_load(void);

#endif
