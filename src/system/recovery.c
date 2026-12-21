/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "recovery.h"
#include "persist.h"

void __attribute__((noreturn)) reset_chip(uint32_t reason)
{
	__disable_irq();
	persist_set(P_RESTART_REASON, reason);
	RSTC->RSTC_CR = 0xA500000D;

	for (;;) {
	}
}

void __attribute__((noreturn)) reset_to_bootloader(void)
{
	persist_set(P_BOOTLOADER_MARK, BOOTLOADER_MARK);
	reset_chip(3);
}
