/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "fault.h"
#include "persist.h"
#include "stopwatch.h"
#include "eventlog.h"
#include "battery.h"
#include "battery_ti.h"
#include "debug.h"
#include "device.h"
#include "flash.h"
#include "flash_regions.h"
#include "fpga.h"
#include "imu.h"
#include "ticks.h"
#include "usb_manager.h"
#include "identity.h"
#include "msg_router.h"
#include "userdata.h"
#include "vrc.h"
#include <string.h>
#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

/* 960 records, from 0x200 into the "descriptors" region */
#define LOG_SIZE 0x1E00u

static struct {
	bool on;
	int8_t flash;
	SemaphoreHandle_t lock;
	uint32_t at;                    /* where the next record goes */
	uint32_t uptime;                /* seconds on */
	uint32_t before;                /* seconds on before the restart */
	uint32_t board, version, radio; /* the last ones recorded */
	uint32_t start;                 /* of the log, in flash's mirror at 0 */
} l;

static bool inside(uint32_t a)
{
	return l.on && a >= l.start && a + 8 <= l.start + LOG_SIZE;
}

static void seek(void)
{
	uint8_t empty[8];

	memset(empty, 0xFF, 8);

	while (inside(l.at)) {
		const volatile uint8_t *r = (const volatile uint8_t *)l.at;
		uint32_t v;

		if (!memcmp((const void *)r, empty, 8))
			return;

		memcpy(&v, (const void *)(r + 1), 4);
		if (r[0] == LOG_BOARD)
			l.board = v;
		else if (r[0] == LOG_VERSION)
			l.version = v;
		else if (r[0] == LOG_RADIO_VERSION)
			l.radio = v;

		l.at += 8;
	}
}

static void record(const uint8_t r[8])
{
	static const uint16_t room[4] = { 0, 768, 2304, 6144 };
	static const uint8_t needs[0x17] = { 0, 0, 0, 0, 1, 0, 2, 0, 1, 0, 1, 0,
	                                     1, 1, 1, 3, 3, 3, 3, 2, 0, 1, 1 };

	if (!r || r[0] >= 0x17 || !l.lock)
		return;
	if (xSemaphoreTake(l.lock, 10) != pdTRUE)
		return;

	seek();
	if (inside(l.at)) {
		uint32_t free = LOG_SIZE - (l.at - l.start);
		uint8_t level = 0;

		for (uint8_t i = 0; i < 4 && room[i] <= free; i++)
			level = i;
		if (needs[r[0]] <= level) {
			uint32_t done = 0;

			device_write(l.flash, l.at, 8, r, &done);
			if (done == 8) {
				debug_log(
					"[Log] recorded entry #%i, %i flash free\n",
					r[0], (int)free);
				l.at += done;
			} else
				debug_log("[Log] error recording entry #%i\n",
				          r[0]);
		}
	}

	xSemaphoreGive(l.lock);
}

static void snapshot(uint8_t *p)
{
	uint64_t v = 0;
	uint32_t up = l.uptime < 0x3FFFFF ? l.uptime : 0x3FFFFF;
	uint8_t route = msg_route();

	v |= (uint64_t)((battery.known ? battery.percent : 0) & 0x7F) << 7;
	v |= (uint64_t)((uint16_t)(battery.volts * 1000.0f) & 0x1FFF) << 14;
	/* 0 on a tracker */
	v |= (uint64_t)(battery_ti_celsius() & 0x3F) << 1;
	v |= (uint64_t)battery_ti_adapter() << 30;
	v |= (uint64_t)usb_power() << 27;
	v |= (uint64_t)(route == ROUTE_USB) << 28;
	v |= (uint64_t)(route == ROUTE_RADIO) << 29;
	v |= (uint64_t)fpga_suspended() << 31;
	v |= (uint64_t)imu_suspended() << 32;
	v |= (uint64_t)vrc_suspended() << 33;
	v |= (uint64_t)up << 34;
	memcpy(p, &v, 7);
}

/* a value record's last 3 bytes */
static uint8_t carry[3] = { 0xFF, 0xFF, 0xFF };

void log_event(uint8_t code)
{
	uint8_t r[8] = { code };

	if (code == LOG_DEBUG_ON ||
	    (code >= LOG_SETTINGS_SAVED && code <= LOG_ERASED))
		snapshot(r + 1);
	else
		memcpy(r + 1, "NoData", 7);

	record(r);
	memcpy(carry, r + 5, 3);
}

void log_update(uint8_t step, uint8_t target, uint8_t ok)
{
	uint8_t r[8] = { step, target, ok };

	record(r);
}

void log_gauge_settings(bool from_store, bool none_stored, bool good)
{
	uint8_t r[8] = { LOG_GAUGE_SETTINGS, 0,           0,   0, good,
	                 from_store,         none_stored, good };

	record(r);
}

void log_failed_check(const char *file, uint16_t line)
{
	uint8_t r[8] = { LOG_FAILED_CHECK, (uint8_t)line,
	                 (uint8_t)(line >> 8) };

	strncpy((char *)r + 3, file, 5);
	record(r);
}

static void value(uint8_t kind, uint32_t v, uint32_t *last)
{
	uint8_t r[8] = { kind };

	if (*last == v)
		return;

	memcpy(r + 1, &v, 4);
	memcpy(r + 5, carry, 3);
	record(r);
	*last = v;
}

void log_radio_version(uint32_t v)
{
	static const uint8_t zero[3];

	memcpy(carry, zero, 3);
	value(LOG_RADIO_VERSION, v, &l.radio);
}

void log_restart(uint8_t note)
{
	uint32_t saved = persist_get(P_RESET_NOTE);
	uint8_t r[8] = { LOG_RESTART, (RSTC->RSTC_SR & RSTC_SR_RSTTYP_Msk) >> 8,
	                 ((saved >> 3) & 0x1F) == 0x18 ? saved & 7 : 0, note };

	memcpy(r + 4, &l.before, 4);
	if (l.before)
		debug_log("Prev. uptime: %i s\n", (int)l.before);

	record(r);
}

static void count_uptime(uint32_t arg)
{
	(void)arg;
	l.uptime++;

	if (l.uptime == 600)
		log_event(LOG_ON_10_MINUTES);
	if (l.uptime == 1800)
		log_event(LOG_ON_30_MINUTES);
	if (l.uptime == 3600)
		log_event(LOG_ON_HOUR);

	/* for "Prev. uptime" after a restart */
	persist_set(P_UPTIME, time_ms() / 1000);
	userdata_life_second();

	if (l.uptime % 14400 == 0)
		log_event(LOG_ON_4_MORE_HOURS);
}

void log_start(void)
{
	static StaticSemaphore_t s;

	if (!l.lock) {
		struct region r;

		l.lock = xSemaphoreCreateMutexStatic(&s);
		FAIL_IF(!l.lock);

		if (!region_get(R_DESCRIPTORS, &r)) {
			l.on = false;
			debug_log("[Log] Init err\n");
			goto rest;
		}

		l.start = l.at = r.offset + 0x200;
		l.before = persist_get(P_UPTIME);
		l.flash = device_open("flash_mcu");
		l.on = l.flash != -1;
		if (!l.on) {
			debug_log("[Log] Init err\n");
			goto rest;
		}

		seek();
		memset(carry, 0xFF, 3);
		value(LOG_BOARD, identity_hwid(), &l.board);
		value(LOG_VERSION, identity_firmware_version(), &l.version);
		debug_log("[Log] %i records programmed (%i max)\n",
		          (int)((l.at - l.start) / 8 & 0xFFFF), 960);
	}
rest:
	userdata_life_start();
	tick_after(count_uptime, 1000, false, 0);
}

void log_erase(void)
{
	debug_log("[Log] Erasing MCU log!\n");
	bool ok = false;

	if (l.on) {
		uint32_t done = 0;

		device_erase(l.flash, l.start, LOG_SIZE, &done);
		ok = done == LOG_SIZE;
		l.board = l.version = l.radio = 0;
		l.at = l.start;
		seek();
		log_event(LOG_ERASED);
		value(LOG_BOARD, identity_hwid(), &l.board);
		value(LOG_VERSION, identity_firmware_version(), &l.version);
	}

	if (!ok)
		debug_log("[Log] Erase errors!\n");
}

uint8_t log_read(uint8_t *to, uint16_t from)
{
	uint8_t n = 0;

	memset(to, 0, 0x3D);

	for (; n < 6; n++) {
		uint32_t a = l.start + 8u * (from + n);
		if (!inside(a) || *(const volatile uint8_t *)a == 0xFF)
			break;

		uint16_t number = from + n;
		memcpy(to + 1 + 10 * n, &number, 2);
		memcpy(to + 3 + 10 * n, (const void *)a, 8);
	}

	to[0] = n;
	return n;
}
