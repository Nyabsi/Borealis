/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "battery_task.h"
#include "battery.h"

static void battery_task(void *arg)
{
	(void)arg;
	battery_begin();

	for (;;)
		battery_step();
}

TaskHandle_t battery_task_start(void)
{
	static StaticTask_t tcb;
	static StackType_t stack[384];

	return xTaskCreateStatic(battery_task, "battery", 384, NULL, 9, stack,
	                         &tcb);
}
