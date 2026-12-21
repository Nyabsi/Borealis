/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef RTOS_H
#define RTOS_H

#include "common.h"
#include "FreeRTOS.h"
#include "task.h"

void vApplicationGetIdleTaskMemory(StaticTask_t **tcb, StackType_t **stack,
                                   uint32_t *words);
void vApplicationGetTimerTaskMemory(StaticTask_t **tcb, StackType_t **stack,
                                    uint32_t *words);

uint8_t load_busy(void);
uint32_t load_run_time(void);

/* hog is over its share, the rest is from the last look */
struct load_watch {
	uint8_t hog;
	uint32_t at, task, clock;
};

void load_watch(struct load_watch *w, uint32_t percent);
void task_let_others_run(void);

#endif
