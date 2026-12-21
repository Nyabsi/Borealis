/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "sob_task.h"
#include "sob.h"

static void sob_task(void *arg)
{
	(void)arg;
	sob_begin();

	for (;;)
		sob_step();
}

TaskHandle_t sob_task_start(void)
{
	static StaticTask_t tcb;
	static StackType_t stack[384];

	return xTaskCreateStatic(sob_task, "sync on beam", 384, NULL, 12, stack,
	                         &tcb);
}
