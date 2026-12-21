/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef FPGA_TIME_H
#define FPGA_TIME_H

#include "common.h"

/* the FPGA's clock */
enum {
	FPGA_US = 48,
	FPGA_MS = 48000,
	FPGA_SECOND = 48000000
};

uint64_t fpga_extend(uint32_t t, int bits);
void fpga_seen_edges(int64_t t);
void fpga_seen_hits(int64_t t);
int64_t fpga_now(void);
void fpga_time(uint32_t t);
bool fpga_ask_time(void);

#endif
