/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "battery.h"
#include "battery_task.h"
#include "mp2667.h"
#include "adc.h"
#include "battery_ti.h"
#include "config.h"
#include "debug.h"
#include "eventlog.h"
#include "led_policy.h"
#include "listener.h"
#include "pins.h"
#include "msg_router.h"
#include "recovery.h"
#include "usb_manager.h"
#include "vrc.h"
#include "FreeRTOS.h"
#include "task.h"

struct battery battery = { .charge = CHARGE_UNKNOWN };

/* setting battery_manager 1 is this file, 0 battery_ti.c, anything else none */
static uint8_t manager_is = 1;

static uint32_t manager(void)
{
	return manager_is;
}

static void choose(void)
{
	manager_is = (uint8_t)config_int("battery_manager", 0);
}

#define LV_GAIN 0.0011475099f
#define LV_OFFSET (-0.19348949f)

#define LOW_READINGS 2 /* 5 s each */
#define START_EXTRA_MV 50

/* only off_percent and off_mv are used */
static struct {
	uint8_t off_percent;
	uint16_t off_mv;
	uint8_t critical_percent;
	uint16_t critical_mv;
	float lv_gain, lv_offset;
} limits;

static void limits_read(void)
{
	limits.lv_gain = config_float("lv_adc_gain", LV_GAIN);
	limits.lv_offset = config_float("lv_adc_offset", LV_OFFSET);
	limits.off_percent = (uint8_t)config_int("batt_percentage_auto_off", 0);
	limits.off_mv = (uint16_t)config_int("battery_mv_minimum", 3250);
	limits.critical_percent =
		(uint8_t)config_int("batt_percentage_critical", 1);
	limits.critical_mv = (uint16_t)config_int("battery_mv_critical", 3100);

	if (limits.off_percent > 50)
		limits.off_percent = 50;
	if (limits.critical_percent > 50)
		limits.critical_percent = 50;
}

static uint8_t low_readings;

bool battery_low(void)
{
	if (manager() != 1)
		return manager() == 0 && battery_ti_low();
	return low_readings >= LOW_READINGS;
}

bool battery_manager_started(void)
{
	choose();
	return manager() != 0 || battery_ti_started();
}

bool battery_there(void)
{
	if (manager() == 1)
		return mp2667_there();
	return battery_ti_on() && battery_ti_detected();
}

static int32_t listeners;
static bool listeners_made;

bool battery_on_event(void (*call)(uint32_t), uint32_t which)
{
	choose();
	if (manager() > 1)
		return false;

	vTaskSuspendAll();
	if (!listeners_made || listeners == -1) {
		listeners = listener_new();
		listeners_made = true;
	}

	xTaskResumeAll();
	return listener_add(listeners, call, which);
}

void battery_notify(uint32_t what)
{
	listener_post(listeners, what);
}

bool usb_power(void)
{
	return PIOA->PIO_PDSR & (1u << 20);
}

static volatile uint32_t sample;
static volatile bool sample_ready, sample_pending;

static void sampled(uint32_t v)
{
	sample = v;
	sample_ready = true;
	sample_pending = false;
}

static float level_at(float volts)
{
	static const struct {
		float level, volts;
	} t[] = { { 0.0f, 0.0f },     { 0.0f, 3.19f },    { 0.026f, 3.366f },
	          { 0.037f, 3.4f },   { 0.054f, 3.424f }, { 0.092f, 3.45f },
	          { 0.162f, 3.518f }, { 0.222f, 3.554f }, { 0.279f, 3.581f },
	          { 0.295f, 3.584f }, { 0.342f, 3.601f }, { 0.445f, 3.642f },
	          { 0.495f, 3.667f }, { 0.547f, 3.702f }, { 0.89f, 4.061f },
	          { 0.965f, 4.151f }, { 1.0f, 4.2f },     { 1.0f, 10.0f } };

	unsigned i = 1;
	while (i < sizeof t / sizeof *t - 1 && t[i].volts < volts)
		i++;
	return t[i - 1].level +
	       (volts - t[i - 1].volts) * ((t[i].level - t[i - 1].level) /
	                                   (t[i].volts - t[i - 1].volts));
}

static float to_volts(float adc)
{
	return config_float("hv_adc_offset", -0.49576345f) +
	       config_float("hv_adc_gain", 0.0019927635f) * adc;
}

static bool too_low(float volts, uint16_t extra_mv)
{
	float mv = volts * 1000.0f;
	if (mv <= 2000.0f)
		return false;
	return mv < (float)(limits.off_mv + extra_mv) ||
	       level_at(volts) * 100.0f <= (float)limits.off_percent;
}

static void low_look(float volts)
{
	if (usb_power() || !too_low(volts, 0)) {
		low_readings = 0;
		return;
	}

	if (low_readings < LOW_READINGS)
		low_readings++;

	debug_log("PM: Low Batt - %d mV (%d/%d)\n", (int)(volts * 1000.0f),
	          low_readings, LOW_READINGS);
	if (battery_low())
		battery_notify(BATTERY_LEVEL);
}

static bool steady(uint32_t now, uint32_t before, bool rising)
{
	static unsigned n;

	if (rising ? now > before : now < before) {
		if (++n > 3) {
			n = 0;
			return true;
		}

		return false;
	}

	n = 0;
	return false;
}

bool battery_dump;

static volatile bool tell;

void battery_tell(void)
{
	tell = true;
}

static void connected(uint32_t e)
{
	(void)e;
	battery_tell();
}

static uint32_t last;

static void measured(uint32_t adc, uint32_t *last_out, uint8_t *status_out)
{
	uint8_t status = 0;

	*last_out = last;
	*status_out = 0;
	bool charging = false;

	battery.usb = usb_power();
	if (!battery.usb || !mp2667_status(&status))
		status = 0;

	*status_out = status;

	if (battery.usb && status == 0) {
	} else if (battery.usb && status == 3) {
	} else if (battery.usb) {
		if (!steady(adc, last, true) && last)
			return;

		charging = true;
	} else {
		if (!steady(adc, last, false) && last)
			return;
	}

	last = adc;
	*last_out = last;
	float volts = to_volts((float)adc);
	battery.volts = volts;
	battery.millivolts = volts > 0 ? (uint16_t)(volts * 1000.0f) : 0;

	if (charging) /* the charger lifts the voltage */
		volts = volts < config_float("battery_transition_voltage",
		                             4.1163788f) ?
		                config_float("battery_ci_offset", -0.6116473f) +
		                        config_float("battery_ci_slope",
		                                     1.1063725f) *
		                                volts :
		                config_float("battery_cv_offset", -8.591612f) +
		                        config_float("battery_cv_slope",
		                                     3.044961f) *
		                                volts;

	uint32_t p = status == 3 ? 100 :
	             volts > 0   ? (uint32_t)(level_at(volts) * 100.0f) :
	                           0;
	battery.percent = p > 100 ? 100 : p;
	battery.known = true;
	battery_tell();
	led_changed();
}

void battery_measured(uint32_t adc)
{
	uint32_t taken;
	uint8_t status;

	measured(adc, &taken, &status);
	if (battery_dump)
		debug_log("ADC Sample %i %i %i %.3f %i\n", (int)adc, (int)taken,
		          battery.percent | (battery.usb ? 0x80 : 0),
		          (double)battery.volts, status);
}

void battery_disconnect(void)
{
	mp2667_battery_off();
}

void battery_print(void)
{
	mp2667_print_state();
	debug_log(" Battery Level = %i, VBATT = %.3fV\n", battery.percent,
	          (double)battery.volts);
	mp2667_print_registers();
}

void battery_begin(void)
{
	battery.charger = mp2667_setup();
	if (battery.charger)
		limits_read();
}

static bool read_now(float *volts)
{
	float sum = 0;
	uint32_t n = 0;

	for (int tries = 0; tries < 50 && n < 8; tries++) {
		if (!sample_pending) {
			sample_pending = true;
			if (!adc_read(ADC_BATTERY, sampled))
				sample_pending = false;
		}

		adc_poll();
		vTaskDelay(2);

		if (sample_ready) {
			sum += (float)sample;
			n++;
			sample_ready = false;
		}
	}

	if (!n)
		return false;

	*volts = to_volts(sum / (float)n);
	return true;
}

void battery_check_start(void)
{
	float volts;

	choose();
	if (manager() != 1 || usb_power() ||
	    config_int("batt_auto_off_disable", 0) || !mp2667_there())
		return;

	limits_read();
	if (!read_now(&volts) || !too_low(volts, START_EXTRA_MV))
		return;

	battery.volts = volts;
	battery.millivolts = (uint16_t)(volts * 1000.0f);
	battery.percent = (uint8_t)(level_at(volts) * 100.0f);
	battery.known = true;
	debug_log("PM: battery flat (%d mV), not starting\n",
	          battery.millivolts);
	log_event(LOG_SWITCHING_OFF);
	led_battery_flat();
	vTaskDelay(200);

	while (pin_is_active(PIN_BUTTON) && !usb_power())
		vTaskDelay(50);
	while (!usb_power()) {
		battery_disconnect();
		vTaskDelay(500);
	}

	reset_chip(RESTART_SWITCHED_ON);
}

static void charge_look(void)
{
	static bool cable;
	static uint8_t said = CHARGE_UNKNOWN, steps;
	uint8_t now;

	if (battery.usb != cable) {
		cable = battery.usb;
		said = battery.charge = CHARGE_UNKNOWN;
		steps = 0;

		if (!cable)
			mp2667_hiz(false);

		led_changed();
		return;
	}

	if (!cable || ++steps < 5)
		return;

	steps = 0;
	if (!mp2667_status(&now))
		now = CHARGE_UNKNOWN;
	if (now == said && now != battery.charge) {
		battery.charge = now;
		led_changed();
	}

	said = now;
}

void battery_step(void)
{
	static float sum;
	static uint32_t n, waited;

	if (battery.charger) {
		if (sample_ready) {
			sum += (float)sample;
			n++;
			sample_ready = false;

			if (!battery.known && n >= 5) {
				battery_measured((uint32_t)(sum / (float)n));
				last = 0;
			}

			if (n >= 25) { /* 5 s */
				battery_measured((uint32_t)(sum / 25.0f));
				low_look(to_volts(sum / 25.0f));
				sum = 0;
				n = 0;
			}
		}

		if (sample_pending) {
			if (++waited > 50)
				sample_pending = false;
		} else {
			waited = 0;
			sample_pending = true;

			if (!adc_read(ADC_BATTERY, sampled))
				sample_pending = false;
		}
	}

	battery.usb = usb_power();
	if (battery.charger)
		charge_look();
	if (tell && battery.known) {
		tell = false;
		vrc_battery(battery.millivolts,
		            battery.percent | (battery.usb ? 0x80 : 0));
	}

	vTaskDelay(200);
}

void battery_start(void)
{
	choose();
	if (manager() == 0)
		battery_ti_manager.start();
	if (manager() != 1)
		return;

	msg_route_listen(connected, ROUTE_CHANGED);
	usb_listen(connected, USB_FLOW_ON);
	battery_task_start();
}
