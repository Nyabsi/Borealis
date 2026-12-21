/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef UNZIP_H
#define UNZIP_H

#include "common.h"

int8_t unzip(const uint8_t *src, uint32_t *src_len, uint8_t **out, uint8_t *buf,
             uint32_t size, uint32_t *out_len, bool first);

#endif
