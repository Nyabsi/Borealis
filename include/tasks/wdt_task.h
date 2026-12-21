/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef WDT_TASK_H
#define WDT_TASK_H

#include <stdbool.h>
#include "FreeRTOS.h"
#include "task.h"

extern volatile bool wdt_petting;

TaskHandle_t wdt_task_start(void);

#endif
