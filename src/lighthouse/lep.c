/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 *	YusufOzmen01 <yusufmarquina@gmail.com>
 */

#include "lep.h"
#include "board_def.h"
#include "light_watch.h"
#include "fault.h"
#include "config.h"
#include "debug.h"
#include "fpga_config.h"
#include "schedule.h"
#include "schedule_beams.h"
#include "schedule_tdm.h"
#include "sob.h"
#include "usb_manager.h"
#include "identity.h"
#include "msg_router.h"
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "lep_types.h"

/* kinds of light event */
enum {
	INVALID,
	CO_SYNC, /* seen with a wider one */
	DEFAULT,
	SYNC,
	AUX,
	IMPORTANT,
	KINDS
};

static struct lep_settings settings;
static uint8_t remap[32];
static bool suspended = true, filter = true, seeded;
static uint32_t lucky = 0x620;
static uint8_t reports = 1; /* 2 or more for the longer report */

/* when one is full, the oldest goes */
static QueueHandle_t pulses, hits;
static volatile bool sync_detect;
static uint8_t conflict; /* a channel two base stations are using */
/* events dropped because their queue was full */
static volatile uint32_t overflows;
/* hits with data since the last report, queued or not */
static uint32_t missed_hits;
static uint32_t most_waiting, turned_away[KINDS];

static void put(QueueHandle_t q, const void *item)
{
	static uint64_t dropped[4];
	BaseType_t wake = pdFALSE;
	while (xQueueSendFromISR(q, item, &wake) != pdTRUE) {
		xQueueReceiveFromISR(q, dropped, &wake);
		if (q == pulses)
			overflows++;
	}

	portYIELD_FROM_ISR(wake);
}

static bool room_for(unsigned kind)
{
	static const struct {
		uint16_t from, to;
	} usb[5] = { { 63, 63 },
	             { 63, 63 },
	             { 96, 127 },
	             { 1000, 1000 },
	             { 1000, 1000 } },
	  other[5] = {
		  { 0, 0 }, { 0, 0 }, { 64, 96 }, { 1000, 1000 }, { 1000, 1000 }
	  };

	if (!filter)
		return true;

	uint32_t n = uxQueueMessagesWaitingFromISR(pulses);
	if ((int32_t)most_waiting < (int32_t)n)
		most_waiting = n;

	uint32_t from = (msg_route() == ROUTE_USB ? usb : other)[kind].from,
		 to = (msg_route() == ROUTE_USB ? usb : other)[kind].to;
	if (n >= to)
		return false;
	if (n < from)
		return true;

	lucky = lucky * 0x19660D + 0x3C6EF35F;
	return lucky % (to - from + 1) > n - from;
}

static struct pulse sync; /* the widest so far, none while width is 0 */
static void add(uint64_t time, uint32_t width, uint8_t sensor, unsigned kind);

static void flush_sync(bool as_co_sync)
{
	if (!sync.width)
		return;

	struct pulse p = sync;
	sync.width = 0;
	add(p.time, p.width, p.sensor, as_co_sync ? CO_SYNC : SYNC);
}

static void add(uint64_t time, uint32_t width, uint8_t sensor, unsigned kind)
{
	if (sync_detect && kind != AUX) {
		sob_pulse(time, width, sensor, kind);
		return;
	}

	if (!room_for(kind)) {
		turned_away[kind]++;
		return;
	}

	if (kind != AUX)
		flush_sync(false);

	struct pulse p = { time, width > 0xFFFE ? 0xFFFE : width, sensor, 0 };
	put(pulses, &p);
}

static void pulse(uint64_t start, uint64_t end, uint8_t sensor, bool other)
{
	if (!seeded) {
		lucky = (uint32_t)start;
		seeded = true;
	}

	if (other) {
		add(start, 0, sensor, AUX);
		return;
	}

	if (sensor >= 32)
		return;

	uint8_t wire = sensor;
#ifdef BOARD_REMAP_AT_INTAKE
	sensor = remap[sensor];
#endif

	uint32_t width = (uint32_t)end + settings.pulse_begin -
	                 settings.pulse_end - (uint32_t)start;
	if (width > 0xFFFE)
		return;
	if (!filter || sync_detect) {
		add(start, width, sensor, DEFAULT);
		return;
	}

	schedule_pulse((int64_t)start, width, wire);
	if (width < 30) {
		add(start, width, sensor, INVALID);
		return;
	}

	if (width <= 2700) {
		add(start, width, sensor, DEFAULT);
		return;
	}

	if (sync.width) {
		int32_t differs = (int32_t)width - sync.width,
			after = (int32_t)((uint32_t)start -
			                  (uint32_t)sync.time);
		if (differs < 0)
			differs = -differs;
		if (differs < 300 && after < 5000) {
			if (after > 0 || sync.width > width) {
				add(start, width, sensor, CO_SYNC);
				return;
			}

			flush_sync(true);
		} else
			flush_sync(false);
	}

	sync.time = start;
	sync.width = width;
	sync.sensor = sensor;
	sync.channel = 0;
}

void lep_edges(uint64_t time, uint32_t bits, uint32_t mask, uint8_t other,
               bool reset)
{
	static uint32_t lit; /* sensors that see light now */
	static uint64_t since[32];

	if (suspended)
		return;
	if (reset)
		lit &= ~bits;
	else if (mask) {
		uint32_t now = (lit & ~mask) | bits, changed = lit ^ now;

		while (changed) {
			uint32_t i = 31 - __CLZ(changed);

			changed &= ~(1u << i);

			if (now & (1u << i))
				since[i] = time;
			else
				pulse(since[i], time, i, false);
		}

		lit = now;
	}

	for (int i = 0; i < 8; i++)
		if (other & (1u << i))
			pulse(time, time, 0xFE - i, true);
}

void lep_demod(uint64_t time, uint32_t a, uint32_t b, uint8_t sensor,
               uint8_t flag)
{
	if (sync_detect) {
		sob_hit(time, a, b, sensor, flag);
		return;
	}

	struct hit h = { time, a, b, sensor, flag };
	if (!flag && (a & b))
		missed_hits++;

	put(hits, &h);
}

static uint8_t report[64] __attribute__((aligned(4)));

void lep_set_reports(uint8_t v)
{
	reports = v;
}

static uint8_t name(uint8_t sensor)
{
#ifdef BOARD_REMAP_AT_INTAKE
	return sensor;
#else
	return sensor < 32 ? remap[sensor] : 0;
#endif
}

static void send_pulses(void)
{
	bool longer = reports >= 2 && msg_route() == ROUTE_USB;
	int n = 0, most = longer ? 9 : 7, size = longer ? 7 : 8;
	struct pulse p;

	report[0] = longer ? OPTICAL_PULSES_LONG : OPTICAL_PULSES;
	if (!longer)
		report[0x39] = 0;
	while (n < most && xQueueReceive(pulses, &p, 0) == pdTRUE) {
		if (msg_route() == ROUTE_RADIO && name(p.sensor) >= 28)
			continue;

		uint32_t t = (uint32_t)p.time;
		uint8_t *r = report + 1 + size * n;

		*r++ = name(p.sensor);
		if (!longer)
			*r++ = 0;

		memcpy(r, &p.width, 2);
		memcpy(r + 2, &t, 4);
		n++;
	}

	if (!n)
		return;
	if (msg_route() == ROUTE_RADIO) {
		msg_send(MSG_OPTICAL, report, 8 * n);
		return;
	}

	for (; n < most; n++)
		/* the shorter one's last two bytes stay as they were */
		memset(report + 1 + size * n, 0xFF, longer ? 7 : 6);

	msg_send(MSG_OPTICAL, report, longer ? 0x40 : 0x3A);
}

static void send_hits(void)
{
	struct hit h;
	int n = 0;

	report[0] = OPTICAL_HITS;
	if (msg_route() != ROUTE_USB)
		xQueueReset(hits);
	else {
		for (; n < 4 && xQueueReceive(hits, &h, 0) == pdTRUE; n++) {
			uint32_t t = (uint32_t)h.time;
			uint8_t *r = report + 1 + 13 * n;

			*r = name(h.sensor) | (h.flag ? 0x80 : 0);
			memcpy(r + 1, &t, 4);
			memcpy(r + 5, &h.a, 4);
			memcpy(r + 9, &h.b, 4);
		}

		for (; n < 4; n++)
			report[1 + 13 * n] = 0xFF;
	}

	static const uint8_t tail[4] = { 0xAA, 0x0D, 0xE4, 0x0D };
	uint16_t count = missed_hits > 0xFFFF ? 0xFFFF : missed_hits;
	memcpy(report + 0x37, tail, 4);
	memcpy(report + OPTICAL_HITS_MISSED, &count, 2);
	missed_hits = 0;
	msg_send(MSG_OPTICAL, report, 0x3B);
}

void lep_found(uint64_t time, uint32_t width, bool slow, uint8_t sensor,
               uint8_t channel, bool turn)
{
	struct pulse p = { time, turn ? 0x8000 | slow << 1 | width : width,
	                   sensor, channel };

	taskENTER_CRITICAL();

	if (room_for(turn ? SYNC : DEFAULT)) {
		while (xQueueSend(pulses, &p, 0) != pdTRUE) {
			struct pulse old;

			xQueueReceive(pulses, &old, 0);
		}
	} else
		turned_away[turn ? SYNC : DEFAULT]++;

	taskEXIT_CRITICAL();
}

void lep_conflict(uint8_t channel)
{
	conflict = channel;
}

static void __attribute__((noinline)) send_found(void)
{
	uint8_t *w = report + 2;
	int last = -1;
	struct pulse p;

	if (conflict) {
		*w++ = 5 + ((conflict - 1) << 4);
		conflict = 0;
	}

	while (w < report + 0x3B && xQueueReceive(pulses, &p, 0) == pdTRUE) {
		uint32_t t = (uint32_t)p.time, v;
		uint8_t sensor = name(p.sensor);
		if (sensor >= 0xF7 && sensor <= 0xFE) {
			if (reports < 3 || msg_route() != ROUTE_USB)
				continue;

			v = (t << 8 >> 4 | (uint32_t)(0xFE - sensor) << 28) + 3;
		} else {
			if (p.channel < 'A')
				continue;
			if (p.channel - 'A' != last) {
				last = p.channel - 'A';
				*w++ = 1 + (last << 4);
			}

			if (p.width & 0x8000)
				v = t << 8 >> 6 | (p.width & 1u) << 26 |
				    ((p.width >> 1) & 1u) << 27;
			else
				v = ((p.width + (t << 1)) << 7 >> 5 |
				     (uint32_t)sensor << 27) +
				    2;
		}

		memcpy(w, &v, 4);
		w += 4;
	}

	if (w == report + 2)
		return;

	report[0] = OPTICAL_FOUND;
	report[1] = w - report - 2;
	light_watch_sent();
	msg_send(MSG_OPTICAL, report,
	         msg_route() == ROUTE_RADIO ? report[1] : 0x40);
}

void lep_sync_detect(bool on)
{
	debug_log("[lep] sync_detect %d\n", on);
	sync_detect = on;

	if (!on) {
		conflict = 0;
		sob_reset();
	}

	xQueueReset(hits);
	missed_hits = 0;
}

bool lep_sync_detecting(void)
{
	return sync_detect;
}

void lep_poll(void)
{
	static uint8_t turns;

	if (suspended)
		return;
	for (int i = 0; i < 10 && msg_ready(MSG_OPTICAL); i++) {
		UBaseType_t p = uxQueueMessagesWaiting(pulses),
			    h = uxQueueMessagesWaiting(hits);
		if (!p && !h)
			return;
		if (p < 6 && h) {
			send_hits();
			turns = 0;
		} else if (turns < 50) {
			if (h)
				turns++;
			if (sync_detect)
				send_found();
			else
				send_pulses();
		} else if (h || turns) {
			send_hits();
			turns = 0;
		}
	}
}

void lep_resume(void)
{
	if (!suspended)
		return;

	fpga_routing();
	suspended = false;
}

void lep_suspend(void)
{
	if (suspended)
		return;

	suspended = true;
	fpga_routing_off();
}

void lep_print(void)
{
	static const char *const kinds[KINDS] = { "INVALID", "CO_SYNC",
	                                          "DEFAULT", "SYNC",
	                                          "AUX",     "IMPORTANT" };
	debug_log("LEP: %s\n", suspended ? "suspended" : "running");
	debug_log("\n");
	debug_log("missing_rising_edge = %d\n", 0);
	debug_log("pulse_queue_overflow = %d\n", (int)overflows);
	debug_log("events queue high water mark = %d\n", (int)most_waiting);

	for (int i = 0; i < KINDS; i++)
		debug_log("dropped LEP_%s events = %d\n", kinds[i],
		          (int)turned_away[i]);

	most_waiting = 0;
	memset(turned_away, 0, sizeof turned_away);
	debug_log("\n");
}

void lep_start(void)
{
	static StaticQueue_t a, b;
	static uint8_t as[128 * sizeof(struct pulse)],
		bs[64 * sizeof(struct hit)];
	struct lep_settings *s = &settings;
	char key[17] = "remap_channel_0";

	pulses = xQueueCreateStatic(128, sizeof(struct pulse), as, &a);
	FAIL_IF(!pulses);
	hits = xQueueCreateStatic(64, sizeof(struct hit), bs, &b);
	FAIL_IF(!hits);
	s->variant = config_int("sensor_variant", identity_hwid() & 0xFF);
	debug_log("[lep] sensor type 0x%x\n", s->variant);

	if (s->variant == 0 || s->variant == SENSOR_KILO ||
	    s->variant == SENSOR_KILO_2_LP)
		s->active_high = true;
	if (s->variant == 2) {
		s->edge_is_end = s->active_high = true;
		s->pulse_begin = 0xB4;
		s->pulse_end = 0x3C;
	}

	if (s->variant != 0 && s->variant != 2 && s->variant != 4 &&
	    !(s->variant >= SENSOR_TS4231 && s->variant <= SENSOR_KILO_2_LP))
		debug_log("\n[lep] Err: sensor variant 0x%x unsupported!\n",
		          s->variant);

	s->edge_is_end = config_int("sensor_edge_is_end", s->edge_is_end) != 0;
	s->active_high = config_int("sensor_active_high", s->active_high) != 0;
	s->pulse_begin = config_int("sensor_pulse_off_beg", s->pulse_begin);
	s->pulse_end = config_int("sensor_pulse_off_end", s->pulse_end);
	s->enable = config_int("sensor_enable", 0xFFFFFFFF);
	s->env_on_a = config_int("sensor_env_on_pin_a", 0);
	debug_log("LEP: enabled:       0x%08x\n", (unsigned)s->enable);
	debug_log("LEP: w/Pin A = Env: 0x%08x\n", (unsigned)s->env_on_a);
	s->bwd = config_int("bwd_config",
	                    s->variant == SENSOR_TS4631 ? 0x499 : 0x392B);
	debug_log("BWD config bits: 0x%04x\n", s->bwd);

	for (int i = 0; i < 32; i++) {
		char *k = key + 14;

		if (i >= 10)
			*k++ = '0' + i / 10;

		*k++ = '0' + i % 10;
		*k = 0;
		remap[i] = config_int(key, i);
	}

	schedule_start(s->variant, config_int("sensor_scheduling", 1) != 0);
	schedule_beams_start(s->variant);
	filter = config_int("lep_queue_filter", 1) != 0;
	fpga_configure(s);
	sob_start(s->variant);
}

uint32_t lep_overflows(void)
{
	return overflows;
}
