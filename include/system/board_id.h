/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef BOARD_ID_H
#define BOARD_ID_H

#include "common.h"

void board_name_from_hwid(uint32_t hwid);
const char *board_product(void);
void board_hwid_settings(uint32_t hwid);

#endif
