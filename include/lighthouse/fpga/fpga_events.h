/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef FPGA_EVENTS_H
#define FPGA_EVENTS_H

#include "common.h"

bool fpga_events_busy(void);
void fpga_events_read(bool demod_first);

#endif
