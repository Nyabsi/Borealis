/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef FPGA_REPORTS_H
#define FPGA_REPORTS_H

#include "common.h"

bool fpga_report_set(const uint8_t *r);
bool fpga_report_get(uint8_t id,
                     void (*reply)(uint8_t, const uint8_t *, uint8_t));

#endif
