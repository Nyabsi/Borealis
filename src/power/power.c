/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 *	YusufOzmen01 <yusufmarquina@gmail.com>
 */

#include "power.h"
#include "power_task.h"
#include "persist.h"
#include "listener.h"
#include "battery.h"
#include "battery_ti.h"
#include "board_def.h"
#include "bq24297.h"
#include "buttons.h"
#include "config.h"
#include "debug.h"
#include "eventlog.h"
#include "fault.h"
#include "fpga.h"
#include "haptics.h"
#include "imu.h"
#include "inputs.h"
#include "led.h"
#include "led_policy.h"
#include "lep.h"
#include "pins.h"
#include "radio.h"
#include "recovery.h"
#include "ticks.h"
#include "usb_manager.h"
#include "msg_router.h"
#include "watchman.h"
#include "vrc.h"
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "power_types.h"

#define NONE 0xFF

#ifndef BOARD_SOFT_OFF_AGAIN_MS
#define BOARD_SOFT_OFF_AGAIN_MS 750
#endif

static volatile uint8_t state = POWER_INIT;
static uint8_t wanted = NONE;
static uint32_t off_ms, on_ms, route_s;

static QueueHandle_t queue;

uint8_t power_state(void)
{
	return state;
}

void power_request(uint8_t s)
{
	struct msg m = { 1, s };

	xQueueSend(queue, &m, 0);
}

static bool no_route(void)
{
	return route_s && !usb_power() && !radio_pairing() &&
	       msg_route() == ROUTE_NONE;
}

static void route_lost(uint32_t arg)
{
	(void)arg;
	if (!no_route())
		return;

	debug_log("PM: No route.  Powering off\n");
	power_request(POWER_OFF);
}

__attribute__((noinline)) void power_check_route(void)
{
	if (no_route())
		tick_after(route_lost, route_s * 1000, true, 0);
	else
		tick_cancel(route_lost, 0);
}

static void tracking(bool on)
{
	if (on) {
		fpga_resume();
		lep_resume();
		imu_resume();
	} else {
		fpga_suspend();
		lep_suspend();
		imu_suspend(false);
	}
}

static void cable_gone(uint32_t arg)
{
	(void)arg;
	if (state != POWER_CHARGING || usb_power())
		return;

	debug_log("PM: USB removed - power off\n");
	power_request(POWER_OFF);
}

void power_usb_event(uint32_t e)
{
	if (e == USB_PLUGGED) {
		tick_cancel(cable_gone, 0);
		if (state == POWER_OFF) {
			debug_log("PM: USB inserted - power on\n");
			power_request(POWER_CHARGING);
		}

		usb_start_if_pc();
	} else if (e == USB_UNPLUGGED) {
		/* a loose plug comes back within this */
		if (state == POWER_CHARGING)
			tick_after(cable_gone, 2000, true, 0);
	} else if (e == USB_CONFIGURED) {
		if (state == POWER_CHARGING && battery_ti_on()) {
			debug_log("PM: charging from USB host; tracking on\n");
			tracking(true);
		}

		return;
	} else
		ASSERT_FAILED();

	power_check_route();
}

static bool woken_by_motion __attribute__((unused));

static bool wake_by_radio; /* setting "wakeup_from_radio" */
static bool woken_by_radio __attribute__((unused));

static void power_radio_event(uint32_t e)
{
	if (e == RADIO_PAIRING || e == RADIO_PAIRED) {
		power_check_route();
		return;
	}

	FAIL_IF(e != RADIO_MESSAGE);
	woken_by_radio = true;

	if (state != POWER_OFF)
		power_request(POWER_ON);
}

static void power_motion_event(uint32_t e)
{
	FAIL_IF(e != IMU_MOVED);
	if (state == POWER_OFF)
		return;

	woken_by_motion = true;
	power_request(POWER_ON);
}

static void power_route_event(uint32_t e)
{
	FAIL_IF(e != ROUTE_CHANGED);
	power_check_route();
	fpga_set_connected(power_light_allowed());
}

/* told 1 when the state changes */
static int32_t power_list;
static bool power_list_made;

bool power_listen(void (*f)(uint32_t), uint32_t events)
{
	vTaskSuspendAll();
	if (!power_list_made) {
		power_list_made = true;
		power_list = listener_new();
	}

	xTaskResumeAll();
	return listener_add(power_list, f, events);
}

/* b_other are on the accessory connector, held they stop the system button from switching off */
static uint8_t b_system, b_other[3];

bool power_button_pressed(void)
{
	return button_pressed(b_system);
}

static bool off_wanted(void)
{
	return button_pressed(b_system) && !button_pressed(b_other[0]) &&
	       !button_pressed(b_other[1]) && !button_pressed(b_other[2]);
}

static bool buttons_ready(void)
{
	const uint8_t b[4] = { b_other[0], b_other[1], b_other[2], b_system };

	for (int i = 0; i < 4; i++)
		if (b[i] != BUTTON_NONE && !pin_ready(button_pin(b[i])))
			return false;
	return true;
}

static void held_to_go_off(uint32_t arg)
{
	(void)arg;
	if (!buttons_ready()) {
		tick_after(held_to_go_off, 250, true, 0);
		return;
	}

	if (!off_wanted() || (state != POWER_ON && state != POWER_INIT))
		return;

	debug_log("PM: System button - off\n");
	power_request(POWER_OFF);
}

static void held_to_go_on(uint32_t arg)
{
	(void)arg;
	debug_log("PM: System button - on\n");
	power_request(POWER_ON);
}

static void button_changed(uint8_t button, uint8_t edge)
{
	if (state == POWER_ON || state == POWER_INIT) {
		if (button == b_system && edge == EDGE_PRESS && off_wanted())
			tick_after(held_to_go_off, off_ms, true, 0);
		else
			tick_cancel(held_to_go_off, 0);
	} else {
		if (button != b_system)
			return;
		if (edge == EDGE_PRESS)
			tick_after(held_to_go_on, on_ms, true, 0);
		else
			tick_cancel(held_to_go_on, 0);
	}
}

static void shut_down(void);

static void still_on(uint32_t arg)
{
	(void)arg;
	debug_log("*** FAILED TO SHUTDOWN ***\n");
	led_shutdown_failed();
	shut_down();
}

static bool silego_off(void)
{
	uint8_t pin = (uint8_t)board_place(F_SYSTEM_BUTTON);
	if (pin == 0xFF)
		return false;
	if (pin_can_interrupt(pin))
		pin_irq_off(pin);

	debug_log("Silego off\n");
	pin_set_mode(pin, 0x28);
	pin_set_dir(pin, true);
	pin_set_active(pin, false);
	vTaskDelay(1 + 1);
	pin_set_active(pin, true);

	return true;
}

static void silego_again(uint32_t arg)
{
	(void)arg;
	silego_off();
}

static void shut_down(void)
{
	static bool said;
	uint32_t wait = 0;
	bool forced = false;

#ifdef BOARD_CRITICAL_CUT_OFF
	forced = battery_ti_critical() && bq24_ok();
#endif

	if (!said)
		log_event(LOG_SWITCHING_OFF);

	uint8_t cable = (uint8_t)board_place(F_CABLE);
	tick_cancel(silego_again, 0);

	for (uint8_t n = 9; !haptics_idle();) {
		vTaskDelay(50 + 1);
		if (n-- == 0)
			break;
	}

	haptics_shutdown();
	vTaskDelay(50 + 1);

	if (battery.charger) {
		while (power_button_pressed())
			vTaskDelay(100 + 1);

		debug_log("MP2667: shutting down\n");
		battery_disconnect();
	} else if (!forced && !said && cable != 0xFF && !pin_is_active(cable) &&
	           silego_off()) {
		tick_after(silego_again, BOARD_SOFT_OFF_AGAIN_MS, false, 0);
		wait = 20000;
	} else if (battery_ti_shut_down())
		wait = 500;

	said = true;
	tick_after(still_on, wait, true, 0);
}

static void go_off(void)
{
	if (usb_power()) {
		power_request(POWER_CHARGING);
		return;
	}

	debug_log("PM: shut down\n");
	if (state != POWER_CHARGING)
		vrc_song(SONG_OFF);

	led_off();
	state = POWER_OFF;
	lep_suspend();
	fpga_suspend();
	imu_suspend(false);
	radio_stop();
	shut_down();
}

static void go_charging(void)
{
	if (state == POWER_ON || state == POWER_STANDBY || state == POWER_SLEEP)
		vrc_song(SONG_OFF);

	debug_log("PM -> charging\n");
	state = POWER_CHARGING;
	watchman_tell(true);
	vrc_resume();

	/* not with an MP2667, so that plugging a tracker in doesn't switch it on */
	if (battery_ti_on() && usb_host()) {
		debug_log("PM: charging from USB host; tracking on\n");
		tracking(true);
	} else {
		debug_log(
			"PM: charging; tracking off until the button is held\n");
		tracking(false);
	}

	usb_start_if_pc();
	radio_stop();

	if (!usb_power())
		tick_after(cable_gone, 2000, true, 0);
}

static void go_on(void)
{
	static const char *const names[] = { "",         "standby", "sleep",
	                                     "charging", "",        "init" };
	debug_log("PM: %s -> on\n", names[state]);
	watchman_tell(true); /* waits until the main task's start is done */
	vrc_resume();

	if (state != POWER_STANDBY)
		fpga_resume(); /* standby leaves the FPGA on */

	imu_resume();
	lep_resume();

	if (state == POWER_SLEEP && wake_by_radio)
		radio_unlisten(power_radio_event,
		               RADIO_MESSAGE); /* the radio never slept */
	else if (state != POWER_STANDBY)
		radio_resume();
	if (state == POWER_CHARGING)
		radio_start_connecting();

	bool sing = true;
	if (state == POWER_INIT) {
		power_check_route();
		sing = !haptics_started();
	}

	state = POWER_ON;
	woken_by_motion = false;

	if (sing)
		vrc_song(SONG_ON);
}

static void go_standby(void)
{
	if (state != POWER_ON)
		return;

	debug_log("PM: on -> standby\n");
	state = POWER_STANDBY;
	watchman_tell(false);
	vrc_suspend();
	lep_suspend();
	imu_suspend(false);
}

static void go_to_sleep(void)
{
	if (state != POWER_ON && state != POWER_STANDBY &&
	    state != POWER_CHARGING)
		return;
	if (state != POWER_CHARGING)
		vrc_song(SONG_OFF);

	led_off();
	debug_log("PM: on, charging, or standby -> sleep\n");
	state = POWER_SLEEP;
	woken_by_motion = woken_by_radio = false;
	fpga_suspend();
	lep_suspend();
	imu_suspend(false);

	if (wake_by_radio) {
		radio_stop_connecting();
		radio_listen(power_radio_event, RADIO_MESSAGE);
	} else
		radio_sleep();
}

static void apply(void)
{
	if (wanted != NONE && wanted != state) {
		if (state == POWER_OFF) {
			debug_log("PM: off -> %d\n", wanted);
			reset_chip(RESTART_SWITCHED_ON);
		}

		switch (wanted) {
		case POWER_ON:
			go_on();
			break;
		case POWER_STANDBY:
			go_standby();
			break;
		case POWER_SLEEP:
			go_to_sleep();
			break;
		case POWER_CHARGING:
			go_charging();
			break;
		case POWER_OFF:
			go_off();
			break;
		}
	}

	wanted = NONE;
}

static uint8_t first_state(void)
{
	uint32_t reason = persist_get(P_RESTART_REASON);
	if (reason) {
		persist_set(P_RESTART_REASON, 0);
		if (reason == RESTART_ASKED || reason == RESTART_UPDATED)
			return POWER_ON;
	}

	/* a headset has no button to switch it on with */
	if (!strcmp(config_text("mode"), "hmd"))
		return POWER_ON;

	/* the battery manager starts after this task */
	for (uint32_t ms = 0; !battery_manager_started() && ms < 5000; ms++)
		vTaskDelay(1);
	if (battery_ti_on())
		battery_ti_wait(1000);

	bool power = usb_power(), there = battery_there();
	debug_log("PM: battery %d power %d\n", there, power);

	return there && power ? POWER_CHARGING : POWER_ON;
}

static void battery_look_again(uint32_t arg)
{
	(void)arg;
	battery_ti_look();
}

static __attribute__((noinline)) void policy_start(void);

void power_begin(void)
{
	policy_start();
	if (battery_ti_on())
		battery_ti_look();

	tick_after(battery_look_again, 10000, false, 0);
	if (battery_ti_on())
		battery_ti_wait(1000);

	wanted = first_state();
}

void power_step(void)
{
	static uint8_t told = 4; /* the state last told */
	struct msg m;

	apply();
	if (state != told) {
		told = state;
		listener_post(power_list, POWER_CHANGED);
	}

	if (xQueueReceive(queue, &m, portMAX_DELAY) == pdTRUE && m.type == 1 &&
	    m.arg != POWER_INIT)
		wanted = m.arg;
}

static bool sleep_mcu __attribute__((unused)), no_auto_off;
static uint32_t sleep_timeout __attribute__((unused));
static uint16_t min_sensors_ma;

bool power_light_allowed(void)
{
	if (battery_ti_on() && battery_ti_low() &&
	    battery_ti_available_ma() < min_sensors_ma)
		return false;
	return msg_route() != ROUTE_NONE;
}

static void battery_changed(uint32_t what)
{
	FAIL_IF(!(what & BATTERY_LEVEL));
	if (battery_ti_adapter() || battery_ti_host())
		return;
	if (no_auto_off || !battery_low())
		return;

	power_request(POWER_OFF);
}

static __attribute__((noinline)) void policy_start(void)
{
	wake_by_radio = config_int("wakeup_from_radio", 0) != 0;
	sleep_mcu = config_int("sleep_mcu", 0) != 0;
	sleep_timeout = config_int("sleep_timeout", 0);
	route_s = config_int("no_route_timeout_sec", 30);
	on_ms = config_int("power_on_button_press_ms", 650);
	off_ms = config_int("power_off_button_press_ms", 3000);
	no_auto_off = config_int("batt_auto_off_disable", 0) != 0;
	battery_on_event(battery_changed, BATTERY_LEVEL);
	imu_listen(power_motion_event, IMU_MOVED);
	usb_listen(power_usb_event,
	           USB_PLUGGED | USB_UNPLUGGED | USB_CONFIGURED);
	radio_listen(power_radio_event, RADIO_PAIRING | RADIO_PAIRED);
	radio_wake_pin(wake_by_radio);
	b_system = button_for(BUTTON_SYSTEM);
	(void)button_for(BUTTON_TRIGGER);
	b_other[0] = button_for(0);
	b_other[1] = button_for(4);
	b_other[2] = button_for(2);
	button_listen(button_changed, b_system, EDGE_PRESS | EDGE_RELEASE);
	button_listen(button_changed, b_other[0], EDGE_PRESS);
	button_listen(button_changed, b_other[1], EDGE_PRESS);
	button_listen(button_changed, b_other[2], EDGE_PRESS);
	msg_route_listen(power_route_event, ROUTE_CHANGED);
	min_sensors_ma = (uint16_t)config_int("min_sensors_current_ma", 300);
}

void power_create(void)
{
	static StaticQueue_t q;
	static uint8_t space[5 * sizeof(struct msg)];

	queue = xQueueCreateStatic(5, sizeof(struct msg), space, &q);
	power_task_start();
}
