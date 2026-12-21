/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "buttons.h"
#include "board_def.h"
#include "stopwatch.h"
#include "config.h"
#include "debug.h"
#include "fault.h"
#include "haptics.h"
#include "pins.h"
#include "ticks.h"
#include <string.h>
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"
#include "buttons_types.h"

#define DELIVER_MS 6
#define LOOK_MS 24

/* entries in the pin table */
static const uint8_t list[] = { BOARD_BUTTONS };

static const struct {
	uint8_t pin, function;
} usual[] = { BOARD_BUTTON_FUNCTIONS };

static struct {
	void (*f)(uint8_t, uint8_t);
	uint8_t button, edges;
} listeners[15];

static struct {
	uint8_t pin, button, pressed;
} polled[10]; /* buttons on FPGA pins are polled, no interrupts */

static uint32_t npolled;

static struct {
	uint8_t button;
	uint16_t us;
} clicks[9];

static QueueHandle_t events;
static uint32_t looked; /* time of the last poll */

static uint8_t place(uint8_t pin)
{
	for (uint8_t i = 0; i < sizeof list; i++)
		if (list[i] == pin)
			return i;
	return BUTTON_NONE;
}

uint8_t button_for(uint8_t function)
{
	char name[20] = "button_function_";

	FAIL_IF(function >= 9);
	name[16] = (char)('0' + function);
	name[17] = 0;
	const char *pin = config_text(name);
	if (config_has(name) && !*pin)
		return BUTTON_NONE;

	uint8_t i = place(pin_index(pin_named(pin)));
	if (i != BUTTON_NONE)
		return i;
	for (unsigned k = 0; k < sizeof usual / sizeof *usual; k++)
		if (usual[k].function == function &&
		    (i = place(usual[k].pin)) != BUTTON_NONE)
			return i;
	return BUTTON_NONE;
}

uint8_t button_pin(uint8_t button)
{
	return button == BUTTON_NONE ? 0 : list[button];
}

void button_listen(void (*f)(uint8_t, uint8_t), uint8_t button, uint8_t edges)
{
	unsigned i;
	for (i = 0; i < 15; i++)
		if (listeners[i].f == f && listeners[i].button == button) {
			listeners[i].edges |= edges;
			return;
		}
	for (i = 0; i < 15; i++)
		if (!listeners[i].f)
			break;

	FAIL_IF(i == 15);
	listeners[i].f = f;
	listeners[i].button = button;
	listeners[i].edges = edges;
}

static bool pressed_now(uint8_t button)
{
	return button != BUTTON_NONE && pin_is_set_up(list[button]) &&
	       pin_ready(list[button]) && pin_is_active(list[button]);
}

bool button_pressed(uint8_t button)
{
	if (button == BUTTON_NONE)
		return false;
	if (pin_on_fpga(list[button]))
		for (unsigned i = 0; i < npolled; i++)
			if (polled[i].button == button)
				return polled[i].pressed;
	return pressed_now(button);
}

static void post(uint8_t button, uint8_t edge, bool from_isr)
{
	for (unsigned i = 0; i < 15; i++) {
		if (!listeners[i].f)
			return;
		if (listeners[i].button != button ||
		    !(listeners[i].edges & edge))
			continue;

		struct event e = { listeners[i].f, button, edge };
		BaseType_t wake = pdFALSE, ok;

		if (from_isr) {
			ok = xQueueSendFromISR(events, &e, &wake);
			portYIELD_FROM_ISR(wake);
		} else
			ok = xQueueSend(events, &e, 0);
		if (ok != pdTRUE)
			debug_log("BTN: failed to queue event\n");
	}
}

static volatile bool wire_is_ours;

void buttons_ignore_system(bool on)
{
	wire_is_ours = on;
}

void buttons_isr(uint8_t pin)
{
	uint8_t i = place(pin);
	if (i == BUTTON_NONE || !events || (pin == PIN_BUTTON && wire_is_ours))
		return;

	post(i, pin_is_active(pin) ? EDGE_PRESS : EDGE_RELEASE, true);
}

void buttons_irqs(void)
{
	for (uint8_t i = 0; i < sizeof list; i++)
		if (!pin_on_fpga(list[i]) && pin_can_interrupt(list[i]))
			pin_enable_irq(list[i], buttons_isr);
}

void buttons_look(void)
{
	looked = time_ms();
	for (unsigned i = 0; i < npolled; i++) {
		bool now = pressed_now(polled[i].button);
		if (polled[i].pressed == now)
			continue;

		polled[i].pressed = now;
		post(polled[i].button, now ? EDGE_PRESS : EDGE_RELEASE, false);
	}
}

static void deliver_events(uint32_t unused)
{
	struct event e;

	(void)unused;

	if (time_ms() - looked >= LOOK_MS)
		buttons_look();
	while (xQueueReceive(events, &e, 0) == pdTRUE)
		e.f(e.button, e.edge);
}

static void click(uint8_t button, uint8_t edge)
{
	for (unsigned i = 0; i < 9; i++) {
		if (clicks[i].button != button)
			continue;
		if (clicks[i].us)
			haptics_pulse(edge == EDGE_PRESS ? clicks[i].us :
			                                   clicks[i].us >> 1,
			              1, 0, 0xFFFE);
		return;
	}
}

void buttons_start(void)
{
	static StaticQueue_t q;
	static uint8_t space[10 * sizeof(struct event)];
	char name[20] = "button_haptics_";

	for (uint8_t i = 0; i < sizeof list; i++) {
		if (!pin_on_fpga(list[i]))
			continue;

		FAIL_IF(npolled >= 10);
		polled[npolled].pin = list[i];
		polled[npolled++].button = i;
	}

	events = xQueueCreateStatic(10, sizeof(struct event), space, &q);
	for (uint8_t i = 0; i < 9; i++) {
		name[15] = (char)('0' + i);
		name[16] = 0;
		int32_t us = (int32_t)config_int(name, 0);
		uint8_t b;
		if (us <= 0 || (b = button_for(i)) == BUTTON_NONE)
			continue;

		clicks[i].button = b;
		clicks[i].us = (uint16_t)us;
		button_listen(click, b, EDGE_PRESS | EDGE_RELEASE);
	}

	tick_after(deliver_events, DELIVER_MS, false, 0);
}
