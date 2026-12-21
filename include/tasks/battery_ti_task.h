/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef BATTERY_TI_TASK_H
#define BATTERY_TI_TASK_H

#include "FreeRTOS.h"
#include "task.h"

TaskHandle_t battery_ti_task_start(void);

#endif
