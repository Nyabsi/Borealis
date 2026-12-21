/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "fpga_task.h"
#include "fpga.h"
#include "rtos.h"

static void fpga_task(void *arg)
{
	(void)arg;
	TASK_TAG_SELF();
	fpga_begin();

	for (;;)
		fpga_step();
}

TaskHandle_t fpga_task_start(void)
{
	static StaticTask_t tcb;
	static StackType_t stack[256];

	return xTaskCreateStatic(fpga_task, "fpga", 256, NULL, 13, stack, &tcb);
}
