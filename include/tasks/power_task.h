/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef POWER_TASK_H
#define POWER_TASK_H

#include "FreeRTOS.h"
#include "task.h"

TaskHandle_t power_task_start(void);
void power_task_disable(void);
void power_task_enable(void);

#endif
