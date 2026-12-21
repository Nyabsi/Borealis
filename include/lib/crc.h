/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef CRC_H
#define CRC_H

#include "common.h"

uint32_t crc32(const void *data, uint32_t n);
uint32_t crc32_more(uint32_t crc, const void *data, uint32_t n);

#endif
