/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef LIGHT_WATCH_H
#define LIGHT_WATCH_H

#include "common.h"

void light_watch_seen(bool known);
void light_watch_sent(void);
void light_watch_step(void);
void light_watch_print(void);

#endif
