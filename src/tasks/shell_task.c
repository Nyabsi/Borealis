/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "shell_task.h"
#include "shell.h"
#include "rtos.h"

static void shell_task(void *arg)
{
	(void)arg;
	TASK_TAG_SELF();
	shell_begin();

	for (;;)
		shell_step();
}

TaskHandle_t shell_task_start(void)
{
	static StaticTask_t tcb;
	static StackType_t stack[384];

	return xTaskCreateStatic(shell_task, "shell", 384, NULL, 6, stack,
	                         &tcb);
}
