/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "battery_ti_task.h"
#include "battery_ti.h"
#include "rtos.h"

static void battery_ti_task(void *arg)
{
	(void)arg;
	TASK_TAG_SELF();
	battery_ti_begin();

	for (;;)
		battery_ti_step();
}

TaskHandle_t battery_ti_task_start(void)
{
	static StaticTask_t tcb;
	static StackType_t stack[384];

	return xTaskCreateStatic(battery_ti_task, "battery", 384, NULL, 9,
	                         stack, &tcb);
}
