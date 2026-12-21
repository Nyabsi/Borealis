/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "sob_search_task.h"
#include "sob.h"

static void background_task(void *arg)
{
	(void)arg;
	sob_search_begin();

	for (;;)
		sob_search_step();
}

TaskHandle_t sob_search_task_start(void)
{
	static StaticTask_t tcb;
	static StackType_t stack[256];

	return xTaskCreateStatic(background_task, "sync on beam bg", 256, NULL,
	                         3, stack, &tcb);
}
