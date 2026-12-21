/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef RECOVERY_H
#define RECOVERY_H

#include "common.h"

#define BOOTLOADER_MARK 0xECAABAC0u

enum {
	RESTART_ASKED = 1,
	RESTART_UPDATED = 2,
	RESTART_SWITCHED_ON = 4,
	RESTART_CONSOLE = 5
};

void reset_to_bootloader(void) __attribute__((noreturn));
void reset_chip(uint32_t reason) __attribute__((noreturn));

#endif
