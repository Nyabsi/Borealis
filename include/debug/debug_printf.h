/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef DEBUG_PRINTF_H
#define DEBUG_PRINTF_H

#include "common.h"

void debug_printf(const char *s, ...) __attribute__((format(printf, 1, 2)));

#endif
