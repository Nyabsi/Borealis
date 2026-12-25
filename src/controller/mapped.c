/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "mapped.h"
#ifdef BOARD_MAPPED
#include "radio.h"
#include "battery.h"
#include "config.h"
#include "debug.h"
#include "spi.h"
#include "usb_manager.h"
#include "msg_router.h"
#include "watchman.h"
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "mapped_types.h"

static struct {
	bool on, found; /* it has answered in step */
	uint8_t dev;
	void (*report)(const uint8_t *);
	bool stopped;     /* an update was given up */
	uint8_t seq;      /* of its last packet, or in an update ours */
	uint32_t version; /* of its firmware */
	bool updating;
	volatile bool busy; /* a packet is under way */
} mi;

/* Received are 1, number, report kind (1-3), -, report, data and tag lengths, -, then those three.
 * Sent are 1, its number back, report kind wanted, flags, data and order lengths, -, -, those two. */
static uint8_t rx[0x48], tx[0x48];

/* orders */
enum {
	O_PAIRING = 3,
	O_PAIRED = 4,
	O_CONNECTED = 5,
	O_DISCONNECTED = 6,
	O_ASK_VERSION = 8,
	O_PULSE = 9,
	O_SONG = 0x0B,
	O_BATTERY_LOW = 0x0C,
	O_CHARGING = 0x0D,
	O_NOT_CHARGING = 0x0E,
	O_POWER_GOOD = 0x0F,
	O_POWER_BAD = 0x10,
	O_HOST = 0x11,
	O_ADAPTER = 0x12,
	O_SOURCE_UNKNOWN = 0x13,
	O_USB_PLUGGED = 0x15,
	O_USB_UNPLUGGED = 0x16,
	O_USB_CONFIGURED = 0x17
};

/* tags */
enum {
	TAG_PAIR = 3,
	TAG_VERSION = 5,
	TAG_RADIO_OFF = 6
};

#define UPDATING 0xFD /* as the first byte, in an update */

/* what we ask in an update */
enum {
	ASK_START = 0,
	ASK_PIECE = 1,
	ASK_FINISH = 2,
	ASK_RUN = 3
};

/* what it answers */
enum {
	SAID_READY = 1,
	SAID_PIECE_TAKEN = 2,
	SAID_PASSED = 3,
	SAID_FAILED = 4,
	SAID_RUNNING = 5,
	SAID_STOP = 7
};

#define PIECE_TRIES 5000

/* flags */
enum {
	T_OUT_OF_STEP = 1,
	T_NOT_1 = 2, /* its first byte wasn't 1 */
	T_FULL = 4,  /* its last data hasn't been fetched */
	T_RADIO = 8  /* the radio is connected */
};

static const struct spi_part rx_parts[2] = { { rx, sizeof rx }, { 0, 0 } },
			     tx_parts[2] = { { tx, sizeof tx }, { 0, 0 } };

static uint8_t from_it[0x3C], to_it[0x3C]; /* data for the PC, and from it */
/* bytes in from_it, sent so far from to_it, in to_it */
static volatile uint8_t from_n, to_at, to_n;

static QueueHandle_t orders;

static void orders_make(void)
{
	static StaticQueue_t q;
	static uint8_t space[0x40 * sizeof(struct order)];

	if (!orders)
		orders = xQueueCreateStatic(0x40, sizeof(struct order), space,
		                            &q);
}

static void order(uint8_t what, uint8_t n, const uint8_t *more)
{
	struct order o = { .what = what, .n = n };
	bool ok;

	if (n)
		memcpy(o.more, more, n);
	if (__get_IPSR()) {
		BaseType_t wake = pdFALSE;

		if (!orders)
			return;

		ok = xQueueSendFromISR(orders, &o, &wake) == pdTRUE;
		portYIELD_FROM_ISR(wake);
	} else {
		orders_make();
		ok = xQueueSend(orders, &o, 0) == pdTRUE;
	}

	if (!ok)
		debug_log("MI: Error, Event Queue Overflow\n");
}

static void peek(struct order *o)
{
	if (xQueuePeek(orders, o, 0) != pdTRUE)
		o->what = o->n = 0;
}

void mapped_pulse(uint32_t us, uint32_t count, uint32_t between_us,
                  uint16_t priority)
{
	uint8_t m[7] = { (uint8_t)us,         (uint8_t)(us >> 8),
	                 (uint8_t)count,      (uint8_t)(count >> 8),
	                 (uint8_t)between_us, (uint8_t)(between_us >> 8),
	                 (uint8_t)priority };

	order(O_PULSE, 7, m);
}

void mapped_song(uint8_t which)
{
	order(O_SONG, 1, &which);
}

void mapped_radio_event(uint32_t e)
{
	if (!mi.on)
		return;
	if (e & RADIO_PAIRING)
		order(O_PAIRING, 0, 0);
	if (e & RADIO_PAIRED)
		order(O_PAIRED, 0, 0);
	if (e & RADIO_CONNECTED) {
		order(O_CONNECTED, 0, 0);
		tx[3] |= T_RADIO;
	}

	if (e & RADIO_DISCONNECTED) {
		order(O_DISCONNECTED, 0, 0);
		tx[3] &= (uint8_t)~T_RADIO;
	}
}

static void battery_event(uint32_t e)
{
	static const struct {
		uint16_t bit;
		uint8_t what;
	} t[] = {
		{ BATTERY_CHARGING, O_CHARGING },
		{ BATTERY_NOT_CHARGING, O_NOT_CHARGING },
		{ BATTERY_POWER_GOOD, O_POWER_GOOD },
		{ BATTERY_POWER_BAD, O_POWER_BAD },
		{ BATTERY_HOST, O_HOST },
		{ BATTERY_ADAPTER, O_ADAPTER },
		{ BATTERY_SOURCE_UNKNOWN, O_SOURCE_UNKNOWN },
		{ BATTERY_LOW, O_BATTERY_LOW },
	};

	for (unsigned i = 0; i < sizeof t / sizeof *t; i++)
		if (e & t[i].bit)
			order(t[i].what, 0, 0);
}

void mapped_usb_event(uint32_t e)
{
	if (!mi.on)
		return;
	if (e == USB_PLUGGED)
		order(O_USB_PLUGGED, 0, 0);
	else if (e == USB_UNPLUGGED)
		order(O_USB_UNPLUGGED, 0, 0);
	else if (e == USB_CONFIGURED)
		order(O_USB_CONFIGURED, 0, 0);
}

bool mapped_write(const uint8_t *data, uint8_t n)
{
	if (n > sizeof to_it)
		n = sizeof to_it;
	if (to_n)
		return false;

	memcpy(to_it, data, n);
	to_n = n;
	to_at = 0;

	return true;
}

bool mapped_read(uint8_t *to, uint8_t *n)
{
	*n = from_n;
	if (!from_n)
		return false;

	memcpy(to, from_it, from_n);
	from_n = 0;

	return true;
}

uint32_t mapped_version(void)
{
	return mi.version;
}

static void tags(const uint8_t *p, uint8_t n)
{
	static const uint8_t more[7] = { 0, 0, 0, 0, 0, 8, 0 };

	for (uint8_t i = 0; i < n; i = (uint8_t)(i + 1 + more[p[i]])) {
		if (p[i] > 6)
			return;
		if (p[i] == TAG_PAIR)
			watchman_ask_isr(ASK_PAIR);
		else if (p[i] == TAG_RADIO_OFF)
			watchman_ask_isr(ASK_RADIO_OFF);
		else if (p[i] == TAG_VERSION) {
			uint32_t v, was = mi.version;

			memcpy(&v, p + i + 1, 4);
			mi.version = v;

			if (v != was)
				debug_log("MI: Peripheral Firmware Rev 0x%X\n",
				          (unsigned)v);
		}
	}
}

static void done(void *unused)
{
	uint8_t msg[0x24], report = rx[4], data = rx[5], tag = rx[6];

	(void)unused;
	mi.busy = false;

	if (rx[0] != 1) {
		tx[3] |= T_NOT_1;
		return;
	}

	tx[3] &= (uint8_t)~T_NOT_1;
	if (rx[2] == 0 || rx[2] >= 4)
		return;
	if (rx[1] != (uint8_t)(mi.seq + 1))
		tx[3] |= T_OUT_OF_STEP;
	else {
		if (!mi.found) {
			debug_log("MI: Device found!\n");
			debug_log("MI: Protocol Rev %X, ReportMode %X\n", rx[0],
			          rx[2]);
			mi.found = true;
		}

		tx[3] &= (uint8_t)~T_OUT_OF_STEP;
	}

	mi.seq = rx[1];
	if (report > 0x40)
		report = 0x40;
	if (data > 0x40 - report)
		data = (uint8_t)(0x40 - report);
	if (tag > 0x40 - report - data)
		tag = (uint8_t)(0x40 - report - data);

	msg[0] = rx[2];
	msg[1] = rx[4];
	memset(msg + 2, 0, 0x22);
	memcpy(msg + 2, rx + 8, report < 0x22 ? report : 0x22);
	mi.report(msg);

	if (data && !from_n && !(tx[3] & T_FULL)) {
		uint8_t n = data < sizeof from_it ? data : sizeof from_it;

		from_n = n;
		memcpy(from_it, rx + 8 + report, n);
	}

	if (tag)
		tags(rx + 8 + report + data, tag);
	if (!mi.version && (rx[1] & 0x3F) == 0x14)
		order(O_ASK_VERSION, 0, 0);
}

uint8_t mapped_poll(void (*report)(const uint8_t *))
{
	struct order o;
	uint8_t at = 0;

	if (!mi.on)
		return 1;

	tx[1] = rx[1];
	tx[3] = (uint8_t)((tx[3] & ~T_FULL) | (from_n ? T_FULL : 0));
	tx[4] = tx[5] = 0;
	memset(tx + 8, 0, 0x40);

	if (mi.found) {
		peek(&o);
		if (to_n) {
			at = (uint8_t)(to_n - to_at);
			if (at + 1 + o.n > 0x40)
				at = (uint8_t)(0x3F - o.n);

			/* wrong when split, a later piece repeats the start of the data */
			memcpy(tx + 8 + to_at, to_it, at);
			tx[4] = at;
			to_at = (uint8_t)(to_at + at);
			if (to_at >= to_n)
				to_n = to_at = 0;
		}

		while (o.what && o.n + at + 1 < 0x40) {
			if (xQueueReceive(orders, &o, 0) != pdTRUE)
				o.what = o.n = 0;

			tx[8 + at++] = o.what;
			memcpy(tx + 8 + at, o.more, o.n);
			at = (uint8_t)(at + o.n);
			tx[5] = (uint8_t)(tx[5] + o.n + 1);
			peek(&o);
		}
	}

	if (!mi.busy && !mi.updating) {
		mi.busy = true;
		mi.report = report;
		spi_queue(mi.dev, rx_parts, tx_parts, done, 0);
	}

	return 0;
}

void mapped_start(void)
{
	uint8_t first = spi_find("mapped_input"),
		other = spi_find("mapped_input_alt");

	memset(&mi, 0, sizeof mi);
	memset(rx, 0, sizeof rx);
	memset(tx, 0, sizeof tx);
	mi.dev = first != SPI_NONE ? first : other;
	if (mi.dev == SPI_NONE)
		return;

	orders_make();
	tx[2] = (uint8_t)config_int("mapped_input_mode_request", 3);
	tx[0] = 1;
	memset(from_it, 0, sizeof from_it);
	from_n = 0;
	memset(to_it, 0, sizeof to_it);
	to_n = to_at = 0;
	radio_listen(mapped_radio_event, RADIO_STATE);
	battery_on_event(battery_event,
	                 BATTERY_CHARGING | BATTERY_NOT_CHARGING |
	                         BATTERY_POWER_GOOD | BATTERY_POWER_BAD |
	                         BATTERY_HOST | BATTERY_ADAPTER |
	                         BATTERY_SOURCE_UNKNOWN | BATTERY_LOW);
	usb_listen(mapped_usb_event,
	           USB_PLUGGED | USB_UNPLUGGED | USB_CONFIGURED);
	mi.on = true;
	debug_log("MI: Initialization Complete\n");
}

static void exchange(uint32_t n)
{
	const struct spi_part r[2] = { { rx, n }, { 0, 0 } },
			      t[2] = { { tx, n }, { 0, 0 } };
	spi_transfer(mi.dev, r, t);
}

void mapped_update_stop(void)
{
	mi.stopped = true;
	mi.updating = false;
}

static uint32_t ask(uint8_t what, uint8_t wanted, uint32_t wait_ms,
                    uint32_t tries)
{
	tx[0] = UPDATING;
	tx[2] = what;
	tx[3] = 0;
	exchange(4);

	for (uint32_t i = 0; i < tries; i++) {
		vTaskDelay(wait_ms);
		exchange(4);

		if (rx[0] == UPDATING && rx[2] == wanted)
			return 0;
	}

	return 1;
}

bool mapped_update_start(void)
{
	debug_log("LWU: Mappeed Input MCU\n");
	if (mi.updating || mi.busy) {
		debug_log("MI DFU: Busy, ignoring start (%i %i)\n", mi.updating,
		          mi.busy);
		return true;
	}

	debug_log("MI DFU: Update Start\n");
	mi.updating = true;
	mi.stopped = false;
	mi.seq = 0;

	if (ask(ASK_START, SAID_READY, 5, PIECE_TRIES)) {
		debug_log("MI DFU: Start failed\n");
		mapped_update_stop();
		return true;
	}

	return false;
}

bool mapped_update_piece(const uint8_t *data, uint32_t n)
{
	if (mi.stopped || mi.busy)
		return true;
	if (n > sizeof tx - 4)
		n = sizeof tx - 4;

	tx[0] = UPDATING;
	tx[1] = mi.seq++;
	tx[2] = ASK_PIECE;
	tx[3] = (uint8_t)n;
	memcpy(tx + 4, data, n);
	exchange(n + 4);
	vTaskDelay(1 + 1);

	for (int i = 0; i < PIECE_TRIES; i++) {
		exchange(n + 4);
		if (rx[0] == UPDATING) {
			if (rx[1] == tx[1] && rx[2] == SAID_PIECE_TAKEN)
				return false;
			if (rx[2] == SAID_STOP) {
				mapped_update_stop();
				debug_log("MI DFU: Slave aborting\n");
				return true;
			}
		}

		vTaskDelay(1);
	}

	debug_log("MI DFU: Fail (%i retries)\n", PIECE_TRIES);
	mapped_update_stop();

	return true;
}

bool mapped_update_finish(uint32_t check)
{
	if (mi.stopped || mi.busy)
		return true;

	tx[0] = UPDATING;
	tx[1] = mi.seq++;
	tx[2] = ASK_FINISH;
	tx[3] = 0;
	memcpy(tx + 4, &check, 4);
	exchange(8);

	for (int i = 0; i < 200; i++) {
		tx[1] = mi.seq++;
		vTaskDelay(1);
		exchange(8);

		if (rx[0] != UPDATING)
			continue;
		if (rx[2] == SAID_PASSED) {
			debug_log("MI DFU: Finish Passed\n");
			return false;
		}

		if (rx[2] == SAID_FAILED) {
			debug_log("MI DFU: Finish Failed\n");
			break;
		}
	}

	mapped_update_stop();
	return true;
}

uint32_t mapped_update_run(void)
{
	debug_log("MI DFU: Loading\n");
	vTaskDelay(10 + 1);
	mi.updating = false;

	if (mi.stopped || mi.busy)
		return 1;
	return ask(ASK_RUN, SAID_RUNNING, 1, 200);
}
#endif
