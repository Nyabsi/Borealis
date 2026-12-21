/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef LISTENER_H
#define LISTENER_H

#include "common.h"

int32_t listener_new(void);
bool listener_add(int32_t list, void (*f)(uint32_t), uint32_t events);
bool listener_remove(int32_t list, void (*f)(uint32_t), uint32_t events);
void listener_post(int32_t list, uint32_t event);

#endif
