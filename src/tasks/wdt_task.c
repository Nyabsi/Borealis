/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "wdt_task.h"
#include "common.h"
#include <wdt.h>

volatile bool wdt_petting = true;

static void wdt_task(void *arg)
{
	(void)arg;
	for (;;) {
		if (wdt_petting)
			wdt_restart(WDT);

		vTaskDelay(500);
	}
}

TaskHandle_t wdt_task_start(void)
{
	static StaticTask_t tcb;
	static StackType_t stack[64];

	return xTaskCreateStatic(wdt_task, "wdt", 64, NULL, 7, stack, &tcb);
}
