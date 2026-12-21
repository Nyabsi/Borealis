/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef PERSIST_H
#define PERSIST_H

#include "common.h"

enum {
	P_BOOTLOADER_MARK,
	P_UPTIME,
	P_RESTART_REASON,
	P_UPDATE_TRIES,
	P_RESET_NOTE,
	P_BOOTLOADER_VERSION
};

uint32_t persist_get(uint32_t i);
void persist_set(uint32_t i, uint32_t v);

#endif
