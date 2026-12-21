/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "listener.h"
#include "debug.h"
#include "fault.h"
#include "FreeRTOS.h"
#include "task.h"
#include "timers.h"
#include "listener_types.h"

/* ten; the check of the number lets 10 through too */
static struct list lists[11];

static struct list *list_of(int32_t i)
{
	FAIL_IF(i == -1 || (uint32_t)i > 10);
	FAIL_IF(!lists[i].taken);

	return &lists[i];
}

__attribute__((used, retain)) int32_t listener_new(void)
{
	int32_t i;

	taskENTER_CRITICAL();

	for (i = 0; i < 10; i++)
		if (!lists[i].taken)
			break;

	if (i == 10) {
		taskEXIT_CRITICAL();
		ASSERT_FAILED();
	}

	for (int k = 0; k < 8; k++)
		lists[i].events[k] = 0;

	lists[i].taken = 1;
	taskEXIT_CRITICAL();

	return i;
}

__attribute__((used, retain)) bool
listener_add(int32_t list, void (*f)(uint32_t), uint32_t events)
{
	if (list == -1 || (uint32_t)list > 10)
		return false;

	struct list *l = list_of(list);
	int k;
	taskENTER_CRITICAL();

	for (k = 0; k < 8; k++)
		if (!l->f[k])
			break;

	FAIL_IF(k == 8);
	l->f[k] = f;
	l->events[k] |= events;
	taskEXIT_CRITICAL();

	return true;
}

__attribute__((used, retain)) bool
listener_remove(int32_t list, void (*f)(uint32_t), uint32_t events)
{
	if (list == -1 || (uint32_t)list > 10)
		return false;

	struct list *l = list_of(list);
	int k;
	taskENTER_CRITICAL();

	for (k = 0; k < 8; k++)
		if (l->f[k] == f)
			break;

	FAIL_IF(k == 8);
	l->events[k] &= ~events;
	if (!l->events[k])
		l->f[k] = 0;

	taskEXIT_CRITICAL();
	return true;
}

static void call(void *f, uint32_t event)
{
	((void (*)(uint32_t))f)(event);
}

static void post_from_isr(int32_t list, uint32_t event)
{
	struct list *l = list_of(list);
	BaseType_t woken = pdFALSE;

	for (int k = 0; k < 8; k++) {
		if (!l->f[k] || !(l->events[k] & event))
			continue;
		if (xTimerPendFunctionCallFromISR(call, (void *)l->f[k], event,
		                                  &woken) != pdPASS)
			debug_log("%s: FAILED TO NOTIFY LISTENER\n",
			          "_listener_notify_from_isr");
	}

	portYIELD_FROM_ISR(woken);
}

__attribute__((used, retain)) void listener_post(int32_t list, uint32_t event)
{
	if (list == -1 || (uint32_t)list > 10)
		return;
	if (__get_IPSR()) {
		post_from_isr(list, event);
		return;
	}

	struct list *l = list_of(list);
	for (int k = 0; k < 8; k++)
		if (l->f[k] && (l->events[k] & event))
			l->f[k](event);
}
