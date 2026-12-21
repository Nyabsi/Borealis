/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef UTILS_H
#define UTILS_H

#include "common.h"

#define WORK_AREA 0x8000 /* bytes */

void *work_area_take(uint32_t n);
void work_area_give(void *p);

#endif
