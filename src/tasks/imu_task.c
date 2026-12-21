/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "imu_task.h"
#include "imu.h"
#include "rtos.h"

static void imu_task(void *arg)
{
	(void)arg;
	TASK_TAG_SELF();
	imu_begin();

	for (;;)
		imu_step();
}

TaskHandle_t imu_task_start(void)
{
	static StaticTask_t tcb;
	static StackType_t stack[256];

	return xTaskCreateStatic(imu_task, "imu", 256, NULL, 14, stack, &tcb);
}
