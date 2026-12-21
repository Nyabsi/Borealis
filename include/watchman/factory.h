/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef FACTORY_H
#define FACTORY_H

#include "common.h"

int factory_set(const uint8_t *r);
int factory_get(const uint8_t **answer);
void factory_analog(uint8_t at, uint16_t v);
void factory_pad(const int16_t *cells, uint32_t n);
void factory_capsense(const int16_t *grip, uint32_t ngrip, const int16_t *pad,
                      uint32_t npad);

#endif
