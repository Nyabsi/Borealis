/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "power_task.h"
#include "board_def.h"
#include "debug.h"
#include "power.h"
#include <stdbool.h>

static TaskHandle_t task;
static bool disabled;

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

	task = xTaskCreateStatic(power_task, "power", 256, NULL, 8, stack,
	                         &tcb);
	return task;
}

void power_task_disable(void)
{
	if (!disabled) {
		debug_log("PM: disable\n");
#ifdef BOARD_POWER_TASK_STOPS
		vTaskSuspend(task);
#endif
	}

	disabled = true;
}

void power_task_enable(void)
{
	if (disabled) {
		debug_log("PM: enable\n");
#ifdef BOARD_POWER_TASK_STOPS
		vTaskResume(task);
#endif
	}

	disabled = false;
}
