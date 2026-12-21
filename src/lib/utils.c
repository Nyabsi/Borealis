/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "utils.h"
#include "config.h"
#include "fault.h"
#include "FreeRTOS.h"
#include "task.h"

static volatile bool taken;

void *work_area_take(uint32_t n)
{
	void *p = 0;

	FAIL_IF(taken);
	FAIL_IF(n > WORK_AREA);
	taskENTER_CRITICAL();

	if (!taken) {
		taken = true;
		p = work_area;
	}

	taskEXIT_CRITICAL();
	return p;
}

void work_area_give(void *p)
{
	FAIL_IF(!taken);
	FAIL_IF(p != work_area);
	taskENTER_CRITICAL();
	taken = false;
	taskEXIT_CRITICAL();
}
