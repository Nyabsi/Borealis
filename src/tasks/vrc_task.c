/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "vrc_task.h"
#include "vrc.h"
#include "rtos.h"

static void vrc_task(void *arg)
{
	(void)arg;
	TASK_TAG_SELF();
	vrc_begin();

	for (;;)
		vrc_step();
}

TaskHandle_t vrc_task_start(void)
{
	static StaticTask_t tcb;
	static StackType_t stack[384];

	return xTaskCreateStatic(vrc_task, "vrc", 384, NULL, 11, stack, &tcb);
}
