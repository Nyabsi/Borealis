/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "radio.h"
#include "board_def.h"
#include "msg_transport_wireless.h"
#include "nrf52.h"
#include "radio_pins.h"
#include "radio_test.h"
#include "radio_update.h"
#include "listener.h"
#include "fault.h"
#include "adc.h"
#include "config.h"
#include "debug.h"
#include "eventlog.h"
#include "haptics.h"
#include "identity.h"
#include "led.h"
#include "mapped.h"
#include "pins.h"
#include "power.h"
#include "spi.h"
#include "ticks.h"
#include "usb_manager.h"
#include "msg_router.h"
#include "watchman.h"
#include "vrc.h"
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"

enum {
	CS = 15
};

enum {
	KNUCKLES = 0x11
};

static bool enabled;
static bool waiting, connected, pairing, armed, ready, asleep = true,
						       quick = true, prefer;
static uint32_t version, id[2];
static uint8_t max_report;
/* from the radio's "connect", bytes 1-4 and 5; never read */
static volatile uint32_t link_a;
static volatile uint8_t link_b;

bool radio_pairing(void)
{
	return pairing;
}

bool radio_pairing_armed(void)
{
	return armed;
}

bool radio_connected(void)
{
	return connected;
}

uint32_t radio_version(void)
{
	return version;
}

bool radio_ready(void)
{
	return connected && !waiting;
}

bool radio_receive(void)
{
	uint8_t in[NRF52_MOST] __attribute__((aligned(4)));
	memset(in, 0, sizeof in);

	if (!nrf52_receive(in) || !in[0])
		return false;

	radio_received(in + 1, in[0] - 1u);
	return true;
}

static void try_connecting(void);
static void stop_connecting(void);

void __attribute__((noinline)) radio_router_event(uint32_t e)
{
	static bool up;
	uint8_t now = msg_route();

	if (e == RADIO_CONNECTED)
		up = true;
	else if (e == RADIO_DISCONNECTED)
		up = false;
	if (now != ROUTE_USB || prefer) {
		uint8_t next = up ? ROUTE_RADIO : ROUTE_NONE;

		if (prefer && !up && usb_available())
			next = ROUTE_USB;
		if (next != now)
			msg_set_route(next);
	}

	if (up || (now == ROUTE_USB && !prefer))
		stop_connecting();
	else
		try_connecting();
}

static int32_t radio_list = -1;
static uint32_t
	wake_listeners; /* how many listen for RADIO_MESSAGE, to wake by */

bool radio_listen(void (*f)(uint32_t), uint32_t events)
{
	vTaskSuspendAll();
	if (radio_list == -1)
		radio_list = listener_new();

	xTaskResumeAll();
	if (events & RADIO_MESSAGE)
		wake_listeners++;
	return listener_add(radio_list, f, events);
}

bool radio_unlisten(void (*f)(uint32_t), uint32_t events)
{
	if (radio_list == -1)
		return false;
	if (events & RADIO_MESSAGE)
		wake_listeners--;
	return listener_remove(radio_list, f, events);
}

static void __attribute__((noinline)) tell(uint32_t e)
{
	listener_post(radio_list, e);
}

static void connect(uint32_t arg)
{
	(void)arg;
	if (usb_host() && !prefer)
		return;

	tell(RADIO_CONNECTING);
	waiting = true;
	nrf52_send(NRF_CONNECT, 0, 0);
}

void radio_start_connecting(void)
{
	if (enabled && !connected && !pairing)
		tick_after(connect, quick ? 1000 : 2000, false, 0);
}

static void try_connecting(void)
{
	if (power_state() != POWER_CHARGING || prefer)
		radio_start_connecting();
}

static void stop_connecting(void)
{
	if (!enabled)
		return;

	tell(RADIO_STOPPED);
	tick_cancel(connect, 0);
}

static void disconnect(void)
{
	if (!enabled)
		return;

	waiting = true;
	nrf52_send(NRF_DISCONNECT, 0, 0);
}

static void ask_to_pair(uint32_t arg)
{
	uint8_t how = 0;

	(void)arg;

	if (!ready) {
		uint8_t on = 1;

		nrf52_send(NRF_SET_EXTRA, &on, 1);
		nrf52_send(NRF_POWER, 0, 0);
		ready = true;
	}

	if (!nrf52_send(NRF_PAIR, &how, 1))
		debug_log("RF: pair fail\n");
}

static void pair_now(uint32_t arg)
{
	tick_after(ask_to_pair, 32000, false, 0);
	ask_to_pair(arg);
}

static void stop_pairing(void)
{
	if (!enabled)
		return;
	if (pairing && !connected)
		log_event(LOG_PAIRING_GIVEN_UP);

	pairing = false;
	tell(RADIO_PAIRED);
	tick_cancel(pair_now, 0);
	tick_cancel(ask_to_pair, 0);
	nrf52_send(NRF_STOP_PAIRING, 0, 0);
}

static void pairing_over(uint32_t arg)
{
	(void)arg;
	stop_pairing();
	radio_start_connecting();
}

static void announce_pairing(void)
{
	vrc_song(SONG_PAIRING);
	tell(RADIO_PAIRING);
}

void radio_arm_pairing(bool on)
{
	armed = on;
	announce_pairing();
}

void radio_pair(void)
{
	if (!enabled)
		return;

	debug_log("RF: pair\n");
	tick_cancel(pairing_over, 0);

	if (!armed) {
		announce_pairing();
		log_event(LOG_PAIRING_STARTED);
	}

	pairing = true;
	stop_connecting();

	if (connected)
		disconnect();

	tick_after(pair_now, 500, true, 0);
	tick_after(pairing_over, 30000, true, 0);
}

void radio_stop(void) /* switching off, or charging */
{
	stop_pairing();
	stop_connecting();
	disconnect();
}

void radio_sleep(void)
{
	if (!enabled || asleep)
		return;

	asleep = true;
	stop_connecting();

	if (!nrf52_send(NRF_DOZE, "doze", 4))
		return;
	if (connected) {
		connected = false;
		tell(RADIO_DISCONNECTED);
	}

	if (nrf52_listening()) {
		nrf52_set_listening(false);
		pin_irq_off(PIN_RADIO);
	}

	vTaskDelay(1 + 1);
}

uint32_t radio_ask_version(void)
{
	if (enabled && !version) {
		waiting = true;
		nrf52_send(NRF_VERSION, 0, 0);
	}

	return version;
}

uint64_t radio_ask_id(void)
{
	if (enabled && !id[0] && !id[1]) {
		waiting = true;
		nrf52_send(NRF_ID, 0, 0);
	}

	return id[0] | (uint64_t)id[1] << 32;
}

void radio_restarting(void)
{
	uint8_t off = 0;

	if (enabled)
		nrf52_send(NRF_SET_EXTRA, &off, 1);
}

bool radio_forget(void)
{
	if (!enabled)
		return false;

	debug_log("RF: Forgetting hosts\n");
	disconnect();
	stop_pairing();

	return nrf52_send(NRF_FORGET, 0, 0);
}

void radio_setting(const uint8_t data[24])
{
	if (enabled)
		nrf52_send(NRF_SETTING, data, 24);
}

void radio_usb_took_over(void)
{
	if (prefer) {
		try_connecting();
		return;
	}

	disconnect();
	stop_connecting();
}

void radio_usb_gone(void)
{
	try_connecting();
}

bool radio_preferred(void)
{
	return prefer;
}

void radio_route_event(uint32_t e)
{
	FAIL_IF(e != ROUTE_CHANGED);
	if (msg_route() == ROUTE_USB && pairing)
		stop_pairing();
}

void radio_disconnect(void)
{
	disconnect();
}

void radio_wake_pin(bool on)
{
	pin_wake(PIN_RADIO, on);
}

void radio_stop_connecting(void)
{
	stop_connecting();
}

void radio_received(const uint8_t *m, uint32_t n)
{
	if (!enabled || !n)
		return;
	if (wake_listeners)
		tell(RADIO_MESSAGE);
	switch (m[0]) {
	case NRF_REPORT:
		if (!connected) {
			connected = true;
			tell(RADIO_CONNECTED);
		}

		if (n >= 2)
			watchman_request_from_radio(m + 1, n - 1);
		break;
	case NRF_CONNECT:
		debug_log("RF: connect\n");
		waiting = false;
		stop_connecting();

		if (n >= 6) {
			uint32_t a;

			memcpy(&a, m + 1, 4);
			link_a = a;
			link_b = m[5];
		} else {
			link_a = 0;
			link_b = 0;
		}

		if (pairing)
			log_event(LOG_PAIRED);
		if (!connected) {
			bool was_pairing = pairing;

			connected = true;
			stop_pairing();
			tell(RADIO_CONNECTED);

			if (was_pairing && msg_route() == ROUTE_USB)
				disconnect();
		}
		break;
	case NRF_DISCONNECT:
		if (identity_hwid() >> 24 != KNUCKLES)
			debug_log("RF: disconnect\n");

		waiting = false;

		if (connected) {
			link_a = 0;
			link_b = 0;
			connected = quick = false;
			tell(RADIO_DISCONNECTED);
		}
		break;
	case NRF_VERSION:
		if (n < 5)
			break;

		waiting = false;
		if (!version)
			memcpy(&version, m + 1, 4);
		break;
	case NRF_ID:
		if (n < 9)
			break;

		waiting = false;
		if (!id[0] && !id[1])
			memcpy(id, m + 1, 8);
		break;
	case NRF_MAX_REPORT:
		if (n < 2)
			break;

		waiting = false;
		if (!max_report)
			max_report = m[1];
		break;
	case NRF_SET_EXTRA:
		nrf52_set_extra(n > 1 && m[1]);
		break;
	case NRF_EXTENSIONS_FOUND:
		if (n != 2)
			break;

		debug_log("RF: Extensions v%i supported, found v%i\n", 1, m[1]);
		radio_pins_offered(m[1]);
		break;
	case NRF_UPDATE_END_TEST:
	case NRF_UPDATE_START:
	case NRF_UPDATE_DATA:
	case NRF_UPDATE_END: { /* a step of its update is done */
		uint16_t status = n > 1 ? m[1] : 1;
		waiting = false;
		radio_update_answered(m[0], status);
		break;
	}
	case NRF_DTM_START:
		if (n > 1 && m[1])
			debug_log("RF: Enter DTM failed: 0x%x\n", m[1]);
		else {
			debug_log("RF: Enter DTM succeeded\n");
			version = 0;
		}
		break;
	case NRF_DTM_COMMAND:
	case NRF_TEST_RECEIVE:
	case NRF_TEST_SEND:
	case NRF_TEST_CARRIER:
	case NRF_TEST_STOP:
	case NRF_TEST_SIGNAL:
		radio_test_result(m[0], m + 1);
		break;
	case NRF_PINS_REPORT:
		if (n - 1 < 5)
			break;
		if (m[1] == RP_CHANGED)
			pin_radio_report((uint8_t)(m[6] + HW_RADIO), m[7] == 2);
		else if (m[1] == RP_ANALOG_READINGS && m[6] < 8 &&
		         n - 1 == 6u + 4u * m[6])
			/* count, then for each a channel, -, value (2 bytes) */
			for (uint8_t k = 0; k < m[6]; k++) {
				uint16_t v = (uint16_t)(m[9 + 4 * k] |
				                        m[10 + 4 * k] << 8);

				adc_radio_value(
					(uint16_t)(m[7 + 4 * k] + ADC_RADIO),
					v < 0x1000 ? v : 0);
			}
		break;
	case 0x57:
	case NRF_POWER:
	case 0x80:
	case NRF_EXTENSIONS:
	case NRF_PINS:
		break;
	default:
		debug_log("RF: bad ID 0x%x %d %d\n", m[0], (int)n, connected);
	}
}

bool radio_reset(void)
{
	if (!enabled || !nrf52_send(NRF_RESET, "RESET", 5))
		return false;

	nrf52_set_extra(false);
	ready = false;

	if (connected) {
		connected = false;
		quick = true;
		tell(RADIO_DISCONNECTED);
	}

	return true;
}

#ifndef BOARD_MAPPED
static bool start(void)
{
	uint8_t on = 1;

	radio_reset();
	vTaskDelay(100 + 1);

	if (!version) {
		radio_ask_version();

		for (int i = 0; !version;) {
			if (i % 100 == 0)
				radio_ask_version();

			vTaskDelay(1);
			if (++i == 3001) {
				debug_log("RF: timeout\n");
				if (nrf52_listening()) {
					nrf52_set_listening(false);
					pin_irq_off(PIN_RADIO);
				}

				return false;
			}
		}

		debug_log("RF: 0x%x\n", (unsigned)version);
		log_radio_version(version);
	}

	nrf52_send(NRF_SET_EXTRA, &on, 1);
	nrf52_send(NRF_POWER, 0, 0);
	radio_ask_id();
	ready = true;
	radio_pins_unknown();

	for (int i = 0; i < 3; i++)
		if (nrf52_send(NRF_EXTENSIONS, 0, 0))
			break;
	return true;
}
#else
static bool start(void)
{
	uint8_t on = 1;

	radio_reset();
	vTaskDelay(100 + 1);
	nrf52_send(NRF_SET_EXTRA, &on, 1);
	vTaskDelay(1 + 1);
	radio_receive();
	version = id[0] = id[1] = max_report = 0;

	for (int i = 0;; i++) {
		if (i % 10 == 0) {
			if (!id[0] && !id[1]) {
				waiting = true;
				nrf52_send(NRF_ID, 0, 0);
			}

			vTaskDelay(1);
			if (!max_report) {
				waiting = true;
				nrf52_send(NRF_MAX_REPORT, 0, 0);
			}

			vTaskDelay(1);
			if (!version) {
				waiting = true;
				nrf52_send(NRF_VERSION, 0, 0);
			}

			vTaskDelay(1);
		}

		radio_receive();
		if (version)
			break;
		if (i >= 100) {
			debug_log("RF: timeout\n");
			if (nrf52_listening()) {
				nrf52_set_listening(false);
				pin_irq_off(PIN_RADIO);
			}

			return false;
		}

		vTaskDelay(1);
		if (version)
			break;
	}

	debug_log("[radio] version: %d\n", (int)version);
	log_radio_version(version);
	debug_log("[radio] device id: 0x%08x%08x\n", (unsigned)id[1],
	          (unsigned)id[0]);
	debug_log("[radio] max watchman report: %d\n", max_report);
	nrf52_send(NRF_POWER, 0, 0);
	ready = true;
	radio_pins_unknown();

	for (int i = 0; i < 3; i++)
		if (nrf52_send(NRF_EXTENSIONS, 0, 0))
			break;
	return true;
}
#endif

void radio_resume(void)
{
	if (!enabled || !asleep)
		return;

	asleep = false;
	if (!nrf52_listening()) {
		pin_irq_on(PIN_RADIO);
		nrf52_set_listening(true);
	}

	if (start())
		radio_start_connecting();
}

bool radio_start(void) /* true if the radio answered */
{
	uint8_t off = 0;

	prefer = config_int("prefer_wireless", 0) != 0;
	enabled = config_int("radio", 0) != 0;
	if (!enabled)
		return false;
	if (radio_list == -1)
		radio_list = listener_new();

	nrf52_set_listening(true);
	pin_irq_setup(PIN_RADIO, watchman_radio_isr);
	pin_irq_on(PIN_RADIO);
	nrf52_send(NRF_SET_EXTRA, &off, 1);

	return start();
}

void radio_switch_off(void)
{
	if (!enabled)
		return;

	radio_reset();
	enabled = false;
}

bool radio_enabled(void)
{
	return enabled;
}

void radio_set_waiting(void)
{
	waiting = true;
}

bool radio_link_ready(void)
{
	return ready;
}

bool radio_takes(uint8_t kind, bool ask)
{
	if (ask && !max_report) {
		waiting = true;
		nrf52_send(NRF_MAX_REPORT, 0, 0);
	}

	return max_report > kind;
}
