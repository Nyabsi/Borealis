/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "rtos.h"
#include "stopwatch.h"
#include "FreeRTOS.h"
#include "task.h"

void vApplicationGetIdleTaskMemory(StaticTask_t **tcb, StackType_t **stack,
                                   uint32_t *words);
void vApplicationGetTimerTaskMemory(StaticTask_t **tcb, StackType_t **stack,
                                    uint32_t *words);

void vApplicationGetIdleTaskMemory(StaticTask_t **tcb, StackType_t **stack,
                                   uint32_t *words)
{
	static StaticTask_t t;
	static StackType_t s[configMINIMAL_STACK_SIZE];

	*tcb = &t;
	*stack = s;
	*words = configMINIMAL_STACK_SIZE;
}

void vApplicationGetTimerTaskMemory(StaticTask_t **tcb, StackType_t **stack,
                                    uint32_t *words)
{
	static StaticTask_t t;
	static StackType_t s[configTIMER_TASK_STACK_DEPTH];

	*tcb = &t;
	*stack = s;
	*words = configTIMER_TASK_STACK_DEPTH;
}

static struct {
	uint32_t passed_us, idle_us;
	struct stopwatch *sw;
	TaskHandle_t idle;
	uint32_t tag, run_time;
} load;

void vApplicationIdleHook(void);
void vApplicationTickHook(void);

void vApplicationIdleHook(void)
{
	if (!load.idle)
		load.idle = xTaskGetCurrentTaskHandle();
	if (!load.sw)
		load.sw = stopwatch_new();

	__WFI();
}

void vApplicationTickHook(void)
{
	load.passed_us = (uint32_t)((double)load.passed_us + 1000.0);
}

void load_switched_out(void)
{
	if (xTaskGetCurrentTaskHandle() == load.idle)
		load.idle_us += (uint32_t)stopwatch_us(load.sw);
}

void load_switched_in(uint32_t tag) /* tag is never read */
{
	load.tag = tag;
	if (xTaskGetCurrentTaskHandle() == load.idle)
		stopwatch_restart(load.sw);
}

uint8_t load_busy(void)
{
	float idle = (float)load.idle_us * 100.0f,
	      passed = (float)load.passed_us;

	load.idle_us = 0;
	load.passed_us = 0;

	return (uint8_t)(100 - (uint32_t)(idle / passed));
}

__attribute__((noinline)) uint32_t load_run_time(void)
{
	uint32_t was = load.run_time,
		 now = (was >> 20 << 20) | DWT->CYCCNT >> 12;
	if (now < was)
		now += 0x100000;

	load.run_time = now;
	return now;
}

void task_let_others_run(void)
{
	UBaseType_t p = uxTaskPriorityGet(NULL);

	vTaskPrioritySet(NULL, 2);
	vTaskPrioritySet(NULL, p);
}

void load_watch(struct load_watch *w, uint32_t percent)
{
	TaskStatus_t t;
	uint32_t now = xTaskGetTickCount(), clock, used, passed;
	if (now - w->at < 50) {
		if (w->hog)
			task_let_others_run();
		return;
	}

	w->at = now;
	t.eCurrentState = eRunning;
	vTaskGetInfo(NULL, &t, pdFALSE, eRunning);
	clock = load_run_time();
	used = t.ulRunTimeCounter - w->task;
	w->task = t.ulRunTimeCounter;
	passed = clock - w->clock;
	w->clock = clock;
	w->hog = passed * percent < used * 100;
	if (w->hog)
		task_let_others_run();
}
