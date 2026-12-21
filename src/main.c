/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "cache.h"
#include "debug_text.h"
#include "fault.h"
#include "recovery.h"
#include "watchdog.h"
#include "watchman_task.h"
#include "wdt_task.h"
#include <pmc.h>

int main(void)
{
	pmc_set_writeprotect(false);
	debug_text_init();
	cache_init();
	fault_traps_init();
	FAIL_IF(!wdt_task_start());
	watchdog_init();
	watchman_task_start();
	vTaskStartScheduler();
	reset_chip(RESTART_ASKED);
}
