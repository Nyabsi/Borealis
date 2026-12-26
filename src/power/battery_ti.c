/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 *	YusufOzmen01 <yusufmarquina@gmail.com>
 */

#include "battery_ti.h"
#include "board_def.h"
#include "battery_ti_task.h"
#include "battery.h"
#include "bq24297.h"
#include "bq27xxx.h"
#include "config.h"
#include "debug.h"
#include "fault.h"
#include "led_policy.h"
#include "pins.h"
#include "ticks.h"
#include "usb_manager.h"
#include "msg_router.h"
#include "vrc.h"
#include <string.h>
#include <pmc.h>
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

/* the task's events */
enum {
	CHARGER_IRQ = 1,
	USB_IN = 2,
	USB_OUT = 4,
	USB_SET_UP = 8,
	USB_STOPPED = 0x40,
	LOOK = 0x80,
	DETECT_TIMEOUT = 0x200,
	LOOK_SOON = 0x400,
	SAY = 0x800,
	TEMPERATURE = 0x1000
};

/* what is known; compared with a copy from before each event */
static struct ti {
	uint8_t on;        /* found the charger */
	uint8_t gauge;     /* found the gauge */
	uint8_t ready;     /* the start is over */
	uint8_t battery;   /* there is one (1000 mV or more) */
	uint8_t detecting; /* waiting to learn what the cable leads to */
	uint8_t gave_up;   /* waited 2 s for that */
	uint8_t usb_set_up;
	uint8_t power_good;
	uint8_t irq_on;
	uint8_t tell;           /* report the level even if nothing changed */
	uint8_t outside_sensor; /* setting use_bq72xxx_ext_ts */
	uint8_t vbus;
	int8_t limit_code;
	uint8_t power_bad;
	uint8_t charging;
	uint8_t faults;
	uint8_t off_percent;
	uint16_t off_mv;
	uint16_t limit_ma;
	uint16_t critical_mv;
	uint32_t charge_ma;
	uint16_t cold_c;
	uint32_t cold_ma;
	uint32_t usb_ma, adapter_ma;
	uint16_t hot_c, hot_ma;
	uint8_t critical_percent;
	uint16_t gauge_firmware;
	uint8_t irq_pin;
	uint16_t mv, mah;
	int16_t ma;
	uint16_t percent, flags, cycles;
	uint8_t connected; /* charging */
	uint8_t done;      /* charged */
	int16_t celsius;
} s;

static QueueHandle_t events;
static int16_t limit_said;
static uint16_t percent_said;
static bool started, usb_ready;
static volatile bool set_up;

bool battery_ti_on(void)
{
	return s.on;
}

void battery_ti_stop(void)
{
	s.on = s.gauge = 0;
}

static void post(uint16_t what)
{
	FAIL_IF(__get_IPSR());
	FAIL_IF(xQueueSend(events, &what, 0) != pdTRUE);
}

void battery_ti_irq(uint8_t pin __attribute__((unused)))
{
	uint16_t what = CHARGER_IRQ;
	BaseType_t wake = pdFALSE;

	if (!s.on)
		return;

	FAIL_IF(xQueueSendFromISR(events, &what, &wake) != pdTRUE);
	portYIELD_FROM_ISR(wake);
}

uint16_t battery_ti_mv(void)
{
	if ((s.on || s.gauge) && bq27_ok())
		s.mv = bq27_millivolts();
	return s.mv;
}

static void battery_look(void)
{
	s.battery = battery_ti_mv() >= 1000;
}

bool battery_ti_detected(void)
{
	if (!s.mv)
		battery_look();
	return s.battery;
}

uint8_t battery_ti_percent(uint8_t *percent) /* 0 when done */
{
	if (!battery_ti_detected() || !(s.on || s.gauge))
		return 0x12;
	if (!percent)
		return 2;
	if (!bq27_percent_known())
		return 0x12;

	*percent = (uint8_t)bq27_percent();
	return 0;
}

static bool under(uint16_t limit_mv, uint8_t limit_percent, const char *say)
{
	uint16_t mv = battery_ti_mv();
	uint8_t percent = 0xFF;
	bool low = mv > 2000 && limit_mv > mv;

	if (!battery_ti_percent(&percent) && limit_percent >= percent)
		low = true;
	if (low)
		debug_log(say, percent, mv);
	return low;
}

bool battery_ti_low(void)
{
	return under(s.off_mv, s.off_percent, "PM: Low Batt - %d%% - %d mV\n");
}

bool battery_ti_critical(void)
{
	return under(s.critical_mv, s.critical_percent,
	             "PM: Critical Batt - %d%% - %d mV\n");
}

bool battery_ti_done(void)
{
	return s.done;
}

bool battery_ti_power_good(void)
{
	return s.on ? s.power_good : 1;
}

bool battery_ti_adapter(void)
{
	return s.vbus == VBUS_ADAPTER;
}

bool battery_ti_host(void)
{
	return s.vbus == VBUS_HOST;
}

bool battery_ti_gave_up(void)
{
	return s.gave_up;
}

int16_t battery_ti_celsius(void)
{
	return s.celsius;
}

void battery_ti_look(void)
{
	if (s.on || s.gauge)
		post(LOOK);
}

bool battery_ti_wait(uint32_t ms) /* for the start to be over */
{
	while (!s.ready) {
		vTaskDelay(1);
		if (!ms--)
			return false;
	}

	return true;
}

static uint16_t input_limit(void)
{
	if (!s.on)
		return 0;

	bq24_input_limit_code((uint8_t *)&s.limit_code);
	s.limit_ma = bq24_input_limit_ma(s.limit_code);

	if (s.limit_code != limit_said) {
		debug_log("Input current limit: %d mA\n", s.limit_ma);
		limit_said = s.limit_code;
	}

	return s.limit_ma;
}

uint16_t battery_ti_available_ma(void)
{
	uint16_t ma = 0;
	uint32_t fast;
	uint8_t r;

	if (!s.on)
		r = 0x13;
	else {
		if (pin_is_active(PIN_CABLE))
			ma = input_limit();
		if (battery_ti_low())
			return ma;
		if (!(r = bq24_fast_ma(&fast)))
			return (uint16_t)(s.charge_ma + ma);
	}

	debug_log("BM: get avail. mA failed (rval=%u)\n", r);
	return ma;
}

static void vbus_forget(void)
{
	debug_log("BM: clear vbus state\n");
	s.vbus = VBUS_NOT_READ;
	s.gave_up = 0;
}

static uint16_t vbus_read(void)
{
	uint8_t before = s.vbus;

	s.vbus = VBUS_NOT_READ;
	s.limit_code = 0;
	bq24_vbus(&s.vbus);
	if (s.vbus != before)
		bq24_print_vbus(s.vbus);
	return input_limit();
}

static void charge_rate(void)
{
	int32_t ma = (int32_t)s.charge_ma;

	if (s.power_good && (s.vbus == VBUS_HOST || s.vbus == VBUS_OTG) &&
	    input_limit() != 500) {
		debug_log("Setting input current limit to %d\n", 500);
		bq24_set_input_ma(500);
	}

	if (s.celsius < (int16_t)s.cold_c) {
		if ((int32_t)s.cold_ma < ma)
			ma = (int32_t)s.cold_ma;
	} else if (s.celsius > (int32_t)s.hot_c) {
		if ((int32_t)s.hot_ma < ma)
			ma = s.hot_ma;
	} else
		ma = (int32_t)(s.vbus == VBUS_ADAPTER ? s.adapter_ma :
		                                        s.usb_ma);
	if ((int32_t)s.charge_ma == ma)
		return;

	s.charge_ma = (uint32_t)ma;
	debug_log("Setting fast charge limit to %d\n", (int)ma);
	bq24_set_fast_ma(ma);
}

static void detect_timeout(uint32_t unused)
{
	(void)unused;
	post(DETECT_TIMEOUT);
}

static void charger_irq(void)
{
	if (s.detecting) {
		tick_cancel(detect_timeout, 0);
		s.detecting = 0;
		s.gave_up = 0;
	}

	s.power_bad = 3;
	bq24_power_bad(&s.power_bad);
	s.power_good = !s.power_bad;
	s.faults = 4;
	/* twice, as the first reading is what was and the second what is */
	bq24_faults(&s.faults);
	bq24_faults(&s.faults);
	if (s.faults & BQ24_CHARGE_FAULT)
		s.gave_up = s.connected = s.done = 0;
	if (s.faults & BQ24_INPUT_FAULT)
		vbus_forget();

	vbus_read();
	if ((s.faults & BQ24_WATCHDOG_FAULT) || s.vbus == VBUS_UNKNOWN)
		bq24_hiz(1);

	charge_rate();
	battery_ti_look();
}

static void look(void) /* asks the gauge and the charger */
{
	if (!(s.on || s.gauge) || !bq27_ok())
		return;

	battery_look();
	s.ma = (int16_t)bq27_average_ma();
	s.mah = bq27_remaining_mah();
	s.cycles = bq27_cycles();
	s.flags = bq27_flags();
	uint16_t percent = bq27_percent();
	if (s.percent != percent) {
		s.percent = percent;
		post(SAY);
	}

	int16_t t = (int16_t)((s.outside_sensor ? bq27_temperature() :
	                                          bq27_inside_temp()) -
	                      2732); /* tenths of a kelvin */
	t = (int16_t)((int16_t)(t < 0 ? t - 5 : t + 5) / 10);
	if (s.celsius != t) {
		s.celsius = t;
		post(TEMPERATURE);
	}

	s.tell = 1;
	if (!s.on)
		return;

	s.charging = BQ24_NOT_CHARGING;
	bq24_charge_state(&s.charging);
	if (s.charging == BQ24_NOT_CHARGING ||
	    s.charging == BQ24_CHARGE_ERROR ||
	    s.charging == BQ24_CHARGE_NOT_READ)
		s.connected = 0;
	else if (s.charging <= BQ24_CHARGE_DONE)
		s.connected = 1;

	s.done = s.charging == BQ24_CHARGE_DONE;
}

static void compare(const struct ti *before)
{
	bool changed = false;

	if (s.vbus != before->vbus) {
		changed = true;
		switch (s.vbus) {
		case VBUS_HOST:
		case VBUS_OTG:
			debug_log("BM: host detected\n");
			battery_notify(BATTERY_HOST);
			break;
		case VBUS_ADAPTER:
			debug_log("BM: power adapter detected\n");
			battery_notify(BATTERY_ADAPTER);
			break;
		case VBUS_UNKNOWN:
			debug_log(
				"BM: unknown VBUS. DPDM detection in progress or no input\n");
			battery_notify(BATTERY_SOURCE_UNKNOWN);
			break;
		case VBUS_NOT_READ:
			debug_log("BM: VBUS state read in progress\n");
			break;
		case VBUS_ERROR:
			debug_log("BM: VBUS state ERROR\n");
			break;
		}
	}

	if (s.power_good != before->power_good) {
		changed = true;
		battery_notify(s.power_good ? BATTERY_POWER_GOOD :
		                              BATTERY_POWER_BAD);
	}

	if (s.faults != before->faults) {
		changed = true;
		battery_notify(BATTERY_FAULT);
	}

	if (s.connected != before->connected) {
		changed = true;
		debug_log("BM: charger %s connected\n",
		          s.connected ? "" : "not");
		battery_notify(s.connected ? BATTERY_CHARGING :
		                             BATTERY_NOT_CHARGING);
	}

	if (s.done && !before->done) {
		changed = true;
		debug_log("BM: charger termination hit\n");
		battery_notify(BATTERY_DONE);
	}

	if (s.percent != before->percent || s.mv != before->mv) {
		changed = true;
		battery_notify(BATTERY_LEVEL);
	}

	if (s.flags != before->flags && bq27_low(s.flags)) {
		battery_notify(BATTERY_LOW);
		s.tell = 0;
	} else if (s.tell)
		s.tell = 0;
	else if (!changed)
		return;
	if (bq27_low(s.flags))
		return;

	uint16_t mv = battery_ti_mv();
	uint8_t percent = 0;
	uint8_t r = battery_ti_percent(&percent);
	if (percent != percent_said)
		percent_said = percent;
	if (s.connected)
		percent |= 0x80;
	if (!r)
		vrc_battery(mv, percent);
}

void battery_ti_event(uint16_t what)
{
	struct ti before = s;

	switch (what) {
	case CHARGER_IRQ:
		charger_irq();
		break;
	case USB_OUT:
		s.usb_set_up = 0;
		break;
	case USB_SET_UP:
		s.usb_set_up = 1;
		break;
	case LOOK:
		look();
		break;
	case DETECT_TIMEOUT:
		debug_log("BM: host detect time out\n");
		s.detecting = 0;
		s.gave_up = 1;
		tick_cancel(detect_timeout, 0);
		vbus_read();
		battery_ti_look();
		break;
	case LOOK_SOON:
		battery_ti_look();
		break;
	case SAY:
		debug_log("Batt: %d%%, %d mV, %d mA, %dC\n", s.percent, s.mv,
		          s.ma, s.celsius);
		break;
	case TEMPERATURE:
		if (s.on)
			charge_rate();
		break;
	}

	compare(&before);
}

void battery_ti_usb_event(uint32_t e)
{
	uint16_t what;

	if (e == USB_PLUGGED)
		what = USB_IN;
	else if (e == USB_UNPLUGGED) {
		vbus_forget();
		what = USB_OUT;
	} else if (e == USB_CONFIGURED)
		what = USB_SET_UP;
	else if (e == USB_ABORTED)
		what = USB_STOPPED;
	else if (e == USB_FLOW_ON)
		what = LOOK_SOON;
	else
		ASSERT_FAILED();

	post(what);
}

static void ti_route_event(uint32_t e)
{
	FAIL_IF(e != ROUTE_CHANGED);
	uint8_t r = msg_route_of(2);
	if (r == ROUTE_USB || r == ROUTE_RADIO)
		post(LOOK_SOON);
}

void sysclk_enable_usb(void);
void sysclk_disable_usb(void);

static void usb_pullup_off(void)
{
	pmc_enable_periph_clk(ID_UDP);
	sysclk_enable_usb();
	UDP->UDP_TXVC |= UDP_TXVC_TXVDIS;
	UDP->UDP_TXVC &= ~UDP_TXVC_PUON;
	MATRIX->CCFG_SYSIO &= ~0xC00u;
	MATRIX->CCFG_USBMR |= 1;
	vTaskDelay(10 + 1);
	sysclk_disable_usb();
	pmc_disable_periph_clk(ID_UDP);
}

static void charger_settings(void)
{
	bq24_set_charge_mv(config_int("charge_voltage_limit_mv", 4208));
	vTaskDelay(10 + 1);
	bq24_recharge(config_int("recharge_voltage_mv", 100) == 300);
	vTaskDelay(10 + 1);
	uint32_t ma = config_int("charge_current_ma", 512);
	s.charge_ma = ma;
	s.cold_c = (uint16_t)config_int("charging_low_temp_threshold_c",
	                                (uint32_t)-274);
	s.hot_c = (uint16_t)config_int("charging_high_temp_threshold_c", 38);
	s.celsius = (int16_t)(s.cold_c + 1);
	s.cold_ma = config_int("charge_current_low_temp_ma", ma);
	s.hot_ma = (uint16_t)config_int("charge_current_high_temp_ma", 102);
	s.usb_ma = config_int("charge_current_nominal_usb_ma", ma);
	s.adapter_ma = config_int("charge_current_nominal_ac_ma", ma);
	bq24_set_fast_ma((int32_t)s.charge_ma);
	vTaskDelay(10 + 1);
	bq24_set_term_ma(config_int("charge_term_current_ma", 128));
	vTaskDelay(10 + 1);
	bq24_set_sys_min_mv(config_int("sys_min_voltage_mv", 3500));
	vTaskDelay(10 + 1);
}

static uint8_t at_most_50(uint32_t v)
{
	return (uint8_t)v && (uint8_t)v > 50 ? 50 : (uint8_t)v;
}

bool battery_ti_setup(void) /* true if it failed */
{
	s.irq_pin = 22; /* the charger's interrupt pin */
	if (s.on && !s.irq_on) {
		pin_irq_setup(s.irq_pin, battery_ti_irq);
		pin_irq_on(s.irq_pin);
		s.irq_on = 1;
	}

	s.outside_sensor = config_int("use_bq72xxx_ext_ts", 0) != 0;
	s.off_percent = at_most_50(config_int("batt_percentage_auto_off", 5));
	s.off_mv = (uint16_t)config_int("battery_mv_minimum", 3300);
	s.critical_percent =
		at_most_50(config_int("batt_percentage_critical", 1));
	s.critical_mv = (uint16_t)config_int("battery_mv_critical", 3300);

	if (pin_is_active(PIN_CABLE))
		usb_pullup_off();

	bool charger = bq24_start();
	vTaskDelay(20 + 1);
	s.gauge = bq27_start();

	if (!charger) {
		s.on = 0;
		if (s.gauge) {
			msg_route_listen(ti_route_event, ROUTE_CHANGED);
			s.battery = battery_ti_detected();
			s.gauge_firmware = bq27_firmware();
			s.ready = 1;
			battery_ti_look();
		}

		return true;
	}

	usb_listen(battery_ti_usb_event, USB_PLUGGED | USB_UNPLUGGED |
	                                         USB_CONFIGURED | USB_ABORTED |
	                                         USB_FLOW_ON);
	msg_route_listen(ti_route_event, ROUTE_CHANGED);

	s.battery = battery_ti_detected();
	charger_settings();
	bq24_irq_charge_fault(0);
	bq24_irq_battery_fault(0);
	s.power_bad = 3;
	bq24_power_bad(&s.power_bad);
	s.power_good = !s.power_bad;
	s.gauge_firmware = bq27_firmware();

	if (pin_is_active(PIN_CABLE) && !s.detecting) {
		debug_log("BM: detecting host...\n");
		s.detecting = 1;
		s.gave_up = 0;
		tick_after(detect_timeout, 2000, true, 0);
		bq24_hiz(1);
	}

	s.ready = 1;
	battery_ti_look();

	return false;
}

void battery_ti_usb_ready(void)
{
	usb_ready = true;
	if (started && !s.on)
		usb_start_if_pc();
}

void battery_ti_begin(void)
{
	bool failed = battery_ti_setup();

	set_up = true;
	if (failed && usb_ready)
		usb_start_if_pc();

	battery_ti_sync();
}

void battery_ti_step(void)
{
	uint16_t what = 0;
	if (xQueueReceive(events, &what, portMAX_DELAY) == pdTRUE &&
	    (s.on || s.gauge)) {
		battery_ti_event(what);
		battery_ti_sync();
	}
}

void battery_ti_start(void)
{
	static StaticQueue_t q;
	static uint8_t space[30 * sizeof(uint16_t)];

	if (!started)
		events = xQueueCreateStatic(30, sizeof(uint16_t), space, &q);

	s.vbus = VBUS_NOT_READ;
	s.limit_code = 0;
	s.power_bad = 3;
	s.charging = BQ24_CHARGE_NOT_READ;
	s.on = 1;

	if (started)
		return;

	battery_ti_task_start();
	started = true;

#ifdef BOARD_BATTERY_START_WAITS
	while (!set_up)
		vTaskDelay(1);
#endif
}

bool battery_ti_started(void)
{
	return started;
}

void battery_ti_sync(void)
{
	/* battery.charger isn't set, which means the MP2667 */
	battery.known = (s.on || s.gauge) && s.battery;
	battery.percent = (uint8_t)s.percent;
	battery.millivolts = s.mv;
	battery.volts = (float)s.mv / 1000.0f;
	led_changed();
}

bool battery_ti_shut_down(void)
{
	if (!bq24_ok())
		return false;

	vTaskDelay(250 + 1);
	bq24_set_watchdog(0);
	bq24_batfet_off(0);

	return true;
}

void battery_ti_console(int argc, char **argv)
{
	if (!(s.on || s.gauge)) {
		debug_log("BM disabled\n");
		return;
	}

	if (argc >= 2) {
		if (s.on && !strcmp(argv[1], "dpdm")) {
			debug_log(
				"BM: force D+/D- detection (note: you should do a 'usb stop' before using this command\n");
			bq24_hiz(1);
			bq24_detect();
			vTaskDelay(1000 + 1);
		}

		if (!strcmp(argv[1], "update")) {
			debug_log("BM: update\n");
			battery_ti_look();
		}

		if (s.on && !strcmp(argv[1], "disable-hiz")) {
			bq24_hiz(1);
			return;
		}
	}

	if (s.on) {
		debug_log("vbus:\n");
		debug_log("\tstate:              %s\n", bq24_vbus_name(s.vbus));
		debug_log("usb:\n");
		debug_log("\tenumerated:         %s\n",
		          s.usb_set_up ? "yes" : "no");
		debug_log("\tpower good:         %s\n",
		          s.power_good ? "yes" : "no");
		debug_log("\tinput cur limit:    %d mA\n", s.limit_ma);
	}

	debug_log("battery:\n");
	debug_log("\tdetected:           %s\n", s.battery ? "yes" : "no");
	if (s.on)
		debug_log("\tin termination:     %s\n", s.done ? "yes" : "no");

	debug_log("\tstate of charge:    %d %%\n", s.percent);
	debug_log("\tvoltage:            %d mV\n", s.mv);
	debug_log("\taverage current:    %d mA\n", s.ma);
	debug_log("\tcapacity remaining: %d mAh\n", s.mah);
	debug_log("fuel gauge:\n");
	int16_t outside = (int16_t)(bq27_temperature() - 2732),
		inside = (int16_t)(bq27_inside_temp() - 2732);
	debug_log("\texternal temp:      %d.%01d C\n", outside / 10,
	          outside - 10 * (outside / 10));
	debug_log("\tinternal temp:      %d.%01d C\n", inside / 10,
	          inside - 10 * (inside / 10));
	debug_log("\tflags:              0x%04x\n", s.flags);
	debug_log("\tcontrol status:     0x%04x\n", bq27_status());
	debug_log("\tcycle_count:        0x%x\n", s.cycles);
	if (s.on) {
		debug_log("charger:\n");
		debug_log("\tconnected:          %s\n",
		          s.connected ? "yes" : "no");
		debug_log("\tstate:              %s\n",
		          bq24_charge_name(s.charging));
	}

	bq27_print();
}

const struct battery_manager battery_ti_manager = {
	battery_ti_start,   battery_ti_wait,       battery_ti_on,
	battery_ti_stop,    battery_ti_percent,    battery_ti_available_ma,
	battery_ti_low,     battery_ti_critical,   battery_ti_done,
	battery_ti_look,    battery_ti_power_good, battery_ti_detected,
	battery_ti_adapter, battery_ti_host,       battery_ti_gave_up,
	battery_ti_mv,      battery_ti_celsius,
};
