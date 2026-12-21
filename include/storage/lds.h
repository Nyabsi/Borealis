/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef LDS_H
#define LDS_H

#include "common.h"

bool lds_read(uint8_t first, uint8_t last, uint32_t at, void *to, uint32_t n);
bool lds_write(uint8_t first, uint8_t last, uint32_t at, const void *from,
               uint32_t n);
void lds_erase(uint8_t first, uint8_t last);

#endif
