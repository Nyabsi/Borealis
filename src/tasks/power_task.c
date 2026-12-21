/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "power_task.h"
#include "power.h"

static void power_task(void *arg)
{
	(void)arg;
	power_begin();

	for (;;)
		power_step();
}

TaskHandle_t power_task_start(void)
{
	static StaticTask_t tcb;
	static StackType_t stack[256];

	return xTaskCreateStatic(power_task, "power", 256, NULL, 8, stack,
	                         &tcb);
}
