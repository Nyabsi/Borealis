/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "msg_router.h"
#include "debug.h"
#include "fault.h"
#include "listener.h"
#include "radio.h"
#include "msg_transport_wireless.h"
#include "ticks.h"
#include "usb_manager.h"
#include "FreeRTOS.h"
#include "task.h"

static uint8_t route = ROUTE_NONE;
/* flow control is on once the PC has asked for something */
static bool streaming;
static bool resumed_now; /* USB resumed in the last 100 ms */

__attribute__((noinline)) void msg_flow_on(void)
{
	if (streaming)
		return;

	debug_log("[msg] flow control enabled\n");
	streaming = true;

	if (route == ROUTE_USB)
		usb_event(USB_FLOW_ON);
}

bool msg_streaming(void)
{
	return streaming;
}

uint8_t msg_route(void)
{
	return route;
}

/* listeners hear of a change while channels 1 and 2 still have the old route */
static uint8_t route_12 = ROUTE_NONE;

uint8_t msg_route_of(uint8_t ch)
{
	return ch ? route_12 : route;
}

static int32_t routes = -1;

void msg_set_route(uint8_t r)
{
	route = r;
	if (r == ROUTE_USB)
		debug_log("[msg] route: USB\n");
	else if (r == ROUTE_RADIO)
		debug_log("[msg] route: wireless\n");
	if (r != ROUTE_RADIO)
		/* also logged after USB */
		debug_log("[msg] route: Unavailable\n");

	listener_post(routes, ROUTE_CHANGED);
	route_12 = r;
}

bool msg_route_listen(void (*f)(uint32_t), uint32_t events)
{
	vTaskSuspendAll();
	if (routes == -1)
		routes = listener_new();

	xTaskResumeAll();
	return listener_add(routes, f, events);
}

static bool available;

bool usb_available(void)
{
	return available;
}

static void resume_settled(uint32_t unused)
{
	(void)unused;
	resumed_now = false;
}

void msg_route_event(uint32_t e)
{
	static bool configured;

	if (e == USB_UNPLUGGED || e == USB_OFF) {
		configured = available = false;
		if (route != ROUTE_USB)
			return;

		/* USB going off by itself keeps it on, as the PC won't ask again */
		if (streaming && (e != USB_OFF || resumed_now)) {
			debug_log("[msg] flow control disabled\n");
			streaming = false;
		}

		msg_set_route(ROUTE_NONE);
		radio_usb_gone();
	} else if (e == USB_CONFIGURED || e == USB_RESUMED) {
		if (e == USB_CONFIGURED)
			configured = true;
		else {
			resumed_now = true;
			tick_after(resume_settled, 100, true, 0);
		}

		if (!configured || !usb_host() || route == ROUTE_USB)
			return;

		available = true;
		if (radio_preferred() && radio_connected())
			return;

		msg_set_route(ROUTE_USB);
		radio_usb_took_over();
	} else
		ASSERT_FAILED();
}

void msg_router_start(void)
{
	vTaskSuspendAll();
	if (routes == -1)
		routes = listener_new();

	xTaskResumeAll();
	radio_listen(radio_router_event, RADIO_CONNECTED | RADIO_DISCONNECTED);
	usb_listen(msg_route_event,
	           USB_UNPLUGGED | USB_RESUMED | USB_CONFIGURED | USB_OFF);
}

bool msg_ready(unsigned channel)
{
	if (route == ROUTE_RADIO)
		return radio_ready();
	return route == ROUTE_USB && usb_ep_ready(channel);
}

void msg_send(unsigned channel, const void *data, uint32_t n)
{
	if (route == ROUTE_RADIO) {
		radio_send(channel, data, n);
		return;
	}

	if (!streaming || !msg_ready(channel))
		return;
	if (n > 64) {
		FAIL_IF(channel == MSG_MOTION);
		FAIL_IF(channel == MSG_OPTICAL);
		ASSERT_FAILED();
	}

	usb_ep_send(channel, data, n);
}
