/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "update.h"
#include "persist.h"
#include "battery_ti.h"
#include "bq27xxx.h"
#include "bq27xxx_update.h"
#include "config.h"
#include "debug.h"
#include "device.h"
#include "eventlog.h"
#include "fault.h"
#include "flash.h"
#include "flash_regions.h"
#include "crc.h"
#include "fpga.h"
#include "mapped.h"
#include "power_task.h"
#include "radio.h"
#include "radio_update.h"
#include "recovery.h"
#include "ticks.h"
#include "userdata.h"
#include "vrc.h"
#include <string.h>
#include <compiler.h>
#include "unzip.h"
#include "utils.h"
#include "FreeRTOS.h"
#include "task.h"
#include "update_types.h"

#define MAGIC 0xC0DEA1DEu
#define TRIES 2
#define RADIO_PIECE 0x30
#define UNSUPPORTED 0x15

/* targets */
enum {
	BOOTLOADER = 1,
	APPLICATION = 2,
	ICE40 = 3,
	GAUGE_FIRMWARE = 5,
	RADIO = 6,
	USER_DATA = 7,
	RADIO_TEST = 8, /* an image the radio runs once */
	GAUGE_SETTINGS = 9,
	SETTINGS = 12,
	MAPPED = 13
};

static struct {
	int8_t flash;
	uint8_t region;
	uint16_t filled;
	uint32_t done;
	struct region r;

	uint8_t page[512] __attribute__((aligned(4)));
} w;

static bool save_open(uint8_t region) /* true if it failed */
{
	w.flash = -1;
	w.filled = 0;
	w.done = 0;
	w.region = region;
	region_clear(region);
	region_get(region, &w.r);
	uint32_t done = 0;
	w.flash = device_open("flash_mcu");
	FAIL_IF(w.flash == -1);
	device_erase(w.flash, w.r.offset, w.r.size, &done);
	if (done != w.r.size) {
		device_close(w.flash);
		return true;
	}

	return false;
}

static bool save_page(void)
{
	if (w.done + sizeof w.page > w.r.size) {
		device_close(w.flash);
		return true;
	}

	device_write(w.flash, w.r.offset + w.done, sizeof w.page, w.page, 0);
	w.done += sizeof w.page;
	w.filled = 0;

	return false;
}

static bool save_write(const uint8_t *data, uint32_t n)
{
	while (n) {
		uint32_t part = sizeof w.page - w.filled;
		if (part > n)
			part = n;

		memcpy(w.page + w.filled, data, part);
		w.filled += part;
		data += part;
		n -= part;

		if (w.filled == sizeof w.page && save_page())
			return true;
	}

	return false;
}

static bool save_close(void)
{
	uint32_t total = w.done + w.filled;

	if (w.filled) {
		memset(w.page + w.filled, 0xFF, sizeof w.page - w.filled);
		if (save_page()) {
			debug_log("LWU: fail\n");
			return true;
		}
	}

	w.r.used = total;
	w.r.crc = crc32((const void *)w.r.addr, total);
	region_set(w.region, &w.r);
	debug_log("LWU: update saved\n");
	device_close(w.flash);
	w.flash = -1;

	return false;
}

static bool footer_good(const struct footer *f, const void *start)
{
	struct footer copy = *f;

	copy.own_crc = 0;

	if (f->own_crc != crc32(&copy, sizeof copy))
		return false;
	if (f->crc != crc32(start, f->length))
		return false;
	return f->magic == MAGIC && f->target;
}

static const struct footer *saved_update(void)
{
	static struct footer f;
	struct region r;

	region_get(R_SCRATCHPAD, &r);
	if (!r.used || r.used == 0xFFFFFFFF)
		return 0;
	if (crc32((const void *)r.addr, r.used) != r.crc) {
		debug_log("LWU: bad CRC\n");
		return 0;
	}

	memcpy(&f, (const uint8_t *)(r.addr + r.used - sizeof f), sizeof f);
	if (!footer_good(&f, (const void *)r.addr)) {
		debug_log("LWU: bad footer\n");
		return 0;
	}

	return &f;
}

static uint32_t tries(void)
{
	return persist_get(P_UPDATE_TRIES);
}

static void tries_set(uint32_t n)
{
	persist_set(P_UPDATE_TRIES, n);
}

static uint8_t wanted; /* the target being received */

static bool start(void)
{
	bool failed = save_open(R_SCRATCHPAD);

	tries_set(0);

	return failed;
}

static bool finish(uint32_t check)
{
	(void)check;
	if (save_close())
		return true;

	const struct footer *f = saved_update();
	if (f && f->target == wanted) {
		debug_log("LWU: update valid\n");
		return false;
	}

	debug_log(f ? "LWU: bad target\n" : "LWU: bad footer\n");
	region_clear(R_SCRATCHPAD);

	return true;
}

static uint32_t unpack_to(uint8_t region) /* 0 when done */
{
	struct region s;
	uint32_t result = 1;
	int8_t res;
	bool failed;

	region_get(R_SCRATCHPAD, &s);
	const uint8_t *start = (const uint8_t *)s.addr, *at = start;
	uint32_t left = s.used;
	uint8_t *buf = work_area_take(WORK_AREA);

	if (save_open(region)) {
		work_area_give(buf);
		return 1;
	}

	for (;;) {
		uint32_t used = left, n;
		uint8_t *out;

		res = unzip(at, &used, &out, buf, WORK_AREA, &n, at == start);
		at += used;
		left -= used;
		failed = false;

		if (res != 0 && res != 1)
			break;

		failed = save_write(out, n);
		if (res == 1 || failed)
			break;
	}

	if (res == 1 && !failed) {
		debug_log("LWU: decompress to region %d OK\n", region);
		result = 0;
	} else
		debug_log("LWU: decompress to region %d error %i, %i\n", region,
		          res, failed);

	work_area_give(buf);
	if (save_close())
		result = 1;
	return result;
}

static uint32_t apply_application(void)
{
	debug_log("LWU: application unsupported\n");
	return UNSUPPORTED;
}

static uint32_t apply_bootloader(void)
{
	debug_log("LWU: bootloader\n");
	return unpack_to(R_BOOTLOADER);
}

static uint32_t apply_fpga(void)
{
	debug_log("LWU: ICE40\n");
	return region_copy(R_ICE40, R_SCRATCHPAD);
}

static uint32_t apply_settings(void)
{
	debug_log("LWU: JSON\n");
	return region_copy(R_STORED_CONF, R_SCRATCHPAD);
}

static bool radio_there(void)
{
	return config_int("radio", 0) != 0;
}

static bool radio_begin(void)
{
	if (radio_there())
		return start();

	debug_log("LWU: no radio\n");
	return true;
}

static bool radio_loaded(uint32_t check)
{
	if (finish(check))
		return true;

	debug_log("LWU: RF update loaded\n");
	return false;
}

static void digest(uint32_t s[4], const uint8_t *p, uint32_t n)
{
	s[0] = s[1] = s[2] = s[3] = 0;
	while (n) {
		uint32_t b[4] = { ~0u, ~0u, ~0u, ~0u }, part = n < 16 ? n : 16;

		memcpy(b, p, part);
		uint32_t in =
			(s[0] ^ b[3] >> 31 ^ (s[0] >> 2 | s[1] << 30) ^
			 (s[0] >> 27 | s[1] << 5) ^ (s[0] >> 29 | s[1] << 3)) &
			1;
		uint32_t s0 = (s[1] << 31 | s[0] >> 1) ^ b[0],
			 s1 = (s[2] << 31 | s[1] >> 1) ^ b[1];
		s[2] = (s[3] << 31 | s[2] >> 1) ^ b[2];
		s[3] = ((b[3] & 0x7FFFFFFF) ^ s[3] >> 1) | in << 31;
		s[0] = s0;
		s[1] = s1;
		p += part;
		n -= part;
	}
}

static uint32_t radio_send_update(bool test)
{
	struct region s;
	uint32_t check[4], seen = 0, sent = 0;
	bool wrong = false, ended = false;

	radio_poked = false;
	if (!radio_there()) {
		debug_log("LWU: no radio\n");
		return 4;
	}

	region_get(R_SCRATCHPAD, &s);
	const uint8_t *p = (const uint8_t *)s.addr;
	uint32_t n = s.used - sizeof(struct footer);

	if (s.used <= sizeof(struct footer))
		goto failed;

	digest(check, p, n);
	if (!radio_start())
		goto failed;

	bool said = radio_update_begin();
	for (;;) {
		uint32_t now = seen | (uint32_t)wrong << 16;
		uint16_t next = (uint16_t)(seen + 1);
		for (int tries = 120;
		     (uint16_t)now != next && tries && !(now >> 16 & 0xFF);
		     tries--) {
			if (radio_poked) {
				radio_poked = false;
				while (radio_receive()) {
				}
			}

			now = radio_update_status();
			vTaskDelay(1);
		}

		wrong = !said || (now >> 16 & 0xFF) || wrong ||
		        (uint16_t)now != next;
		seen = (uint16_t)now;

		if (wrong)
			goto failed;
		if (ended)
			return 0;
		if (sent < n) {
			uint32_t part = n - sent < RADIO_PIECE ? n - sent :
			                                         RADIO_PIECE;

			said = radio_update_data(p, part);
			p += part;
			sent += part;
		} else {
			ended = true;
			said = radio_update_end(check, test);
		}
	}
failed:
	debug_log("LWU: radio err\n");

	return 1;
}

static uint32_t radio_apply(bool test)
{
	uint32_t r = radio_send_update(test);
	if (!r)
		return 0;

	debug_log("LWU: second attempt\n");
	return radio_send_update(test);
}

static uint32_t apply_radio(void)
{
	return radio_apply(false);
}

static uint32_t apply_radio_test(void)
{
	return radio_apply(true);
}

static bool gauge_begin(void)
{
	return bq27_update_refused(BQ27421) || start();
}

static bool gauge2_begin(void)
{
	return bq27_update_refused(BQ27520) || start();
}

static uint32_t apply_gauge_settings(void)
{
	return bq27_apply_settings();
}

static uint32_t apply_gauge_firmware(void)
{
	struct region s;
	uint32_t result = 8;
	bool refused;
	int8_t res;

	if (bq27_fs_begin())
		return 8;

	battery_ti_stop();
	vTaskDelay(200 + 1);
	bq27_set_ok(true);
	region_get(R_SCRATCHPAD, &s);
	const uint8_t *start = (const uint8_t *)s.addr, *at = start;
	uint32_t left = s.used;
	uint8_t *buf = work_area_take(WORK_AREA);
	refused = false;

	for (;;) {
		uint32_t used = left, n;
		uint8_t *out;

		res = unzip(at, &used, &out, buf, WORK_AREA, &n, at == start);
		at += used;
		left -= used;

		if (res != 0 && res != 1)
			break;

		refused = bq27_fs_text(out, n);
		if (res == 1 || refused)
			break;
	}

	if (res == 1 && !refused) {
		debug_log("LWU: fuel gauge OK\n");
		result = 0;
	} else
		debug_log("LWU: fuel gauge err %i, %i\n", res, refused);

	work_area_give(buf);
	bq27_fs_end();
	bq27_set_ok(false);
	battery_ti_start();

	return result;
}

static const struct target {
	uint8_t id;
	bool (*start)(void), (*write)(const uint8_t *, uint32_t),
		(*finish)(uint32_t);
	void (*stop)(void);
	uint32_t (*apply)(void);
	uint32_t seconds; /* give up after this long without data */
} targets[] = {
	{ APPLICATION, start, save_write, finish, 0, apply_application, 2 },
	{ BOOTLOADER, start, save_write, finish, 0, apply_bootloader, 2 },
	{ ICE40, start, save_write, finish, 0, apply_fpga, 2 },
	{ GAUGE_SETTINGS, gauge_begin, save_write, finish, 0,
	  apply_gauge_settings, 2 },
	{ GAUGE_FIRMWARE, gauge2_begin, save_write, finish, 0,
	  apply_gauge_firmware, 2 },
	{ SETTINGS, start, save_write, finish, 0, apply_settings, 2 },
	/* SPI flash is written as it comes */
	{ USER_DATA, userdata_update_start, userdata_update_write,
	  userdata_update_finish, 0, 0, 60 },
	/* a controller's second processor gets it straight */
	{ MAPPED, mapped_update_start, mapped_update_piece,
	  mapped_update_finish, mapped_update_stop, mapped_update_run, 10 },
	{ RADIO, radio_begin, save_write, radio_loaded, 0, apply_radio, 2 },
	{ RADIO_TEST, radio_begin, save_write, radio_loaded, 0,
	  apply_radio_test, 2 },
};

static const struct target *find(uint8_t id)
{
	for (unsigned i = 0; i < sizeof targets / sizeof *targets; i++)
		if (targets[i].id == id)
			return &targets[i];
	return 0;
}

static struct {
	bool active;
	const struct target *t;
	uint32_t timeout;
} u;

static void timed_out(uint32_t unused);

static void failed(void)
{
	tick_cancel(timed_out, 0);
	vrc_update_state(UPDATE_FAILED);
	/* no target logs flash's first byte */
	log_update(LOG_UPDATE_RECEIVED,
	           u.t ? u.t->id : *(const volatile uint8_t *)IFLASH_ADDR, 0);

	if (u.t && u.t->stop)
		u.t->stop();
	if (u.active) {
		u.active = false;
		fpga_resume();
	}
}

static void timed_out(uint32_t unused)
{
	(void)unused;
	debug_log("LWU: Timeout!\n");
	failed();
}

static bool receiving(void)
{
	return u.t && u.timeout && vrc_update_status() != UPDATE_FAILED &&
	       u.active;
}

void update_start(uint8_t target)
{
	vrc_update_state(UPDATE_BUSY);
	u.t = find(target);
	if (!u.t) {
		debug_log("LWU: bad destination\n");
		failed();
		return;
	}

	log_update(LOG_UPDATE_STARTED, target, 1);
	fpga_suspend();
	u.active = true;
	u.timeout = u.t->seconds * 1000;
	if (!u.timeout)
		u.timeout = 2000;

	tick_after(timed_out, u.timeout, true, 0);
	if (u.t->start) {
		wanted = target;
		if (u.t->start()) {
			failed();
			return;
		}
	}

	vrc_update_state(UPDATE_OK);
}

void update_data(const uint8_t *data, uint32_t n)
{
	if (!receiving()) {
		debug_log(
			"DFU: Bad state. firmware_update_start() not called?\n");
		failed();
		return;
	}

	tick_after(timed_out, u.timeout, true, 0);
	vrc_update_state(UPDATE_BUSY);

	if (!u.t->write || u.t->write(data, n)) {
		failed();
		return;
	}

	vrc_update_state(UPDATE_OK);
}

void update_finish(uint32_t check)
{
	if (!receiving()) {
		debug_log(
			"DFU: Bad state. firmware_update_start() not called?\n");
		failed();
		return;
	}

	tick_cancel(timed_out, 0);
	vrc_update_state(UPDATE_BUSY);
	bool bad = !u.t->finish || u.t->finish(check);
	log_update(LOG_UPDATE_RECEIVED, u.t->id, !bad);
	u.t = 0;
	vrc_update_state(bad);
	fpga_resume();
	u.active = false;
}

static void describe(const struct footer *f)
{
	debug_log("LWU:\n");
	debug_log("\tTarget: %i, Payload: %i bytes, CRC: 0x%08x\n",
	          (int)f->target, (int)f->length, (unsigned)f->crc);
	debug_log("\tSignature: %08x (%s)\n", (unsigned)f->magic,
	          f->magic == MAGIC ? "OK" : "BAD");

	if (f->build)
		debug_log("\tBuild Num:  %i\n", (int)f->build);
	if (f->date[0])
		debug_log("\tBuild Date: %s\n", f->date);
	if (f->hash[0])
		debug_log("\tBuild Hash: %s\n", f->hash);
}

void update_apply(void)
{
	const struct footer *f = saved_update();
	if (!f) {
		region_clear(R_SCRATCHPAD);
		return;
	}

	describe(f);
	const struct target *t = find((uint8_t)f->target);
	if (!t) {
		debug_log("LWU: bad target %i\n", (int)f->target);
		return;
	}

	uint32_t n = tries();
	if (n >= TRIES) {
		region_clear(R_SCRATCHPAD);
		debug_log("LWU: max update attempts (%i)\n", TRIES);
		tries_set(0);
		log_update(LOG_UPDATE_APPLIED, t->id, 0);
		return;
	}

	tries_set(n + 1);
	power_task_disable();
	uint32_t r = t->apply();
	power_task_enable();

	if (!r) {
		debug_log("LWU: update applied\n");
		tries_set(0);
		region_clear(R_SCRATCHPAD);
		log_update(LOG_UPDATE_APPLIED, t->id, 1);
		reset_chip(RESTART_UPDATED);
	}

	if (r == UNSUPPORTED) {
		debug_log("LWU: target unsupported\n");
		tries_set(n);
	} else
		debug_log("LWU: update fail %d\n", (int)r);
}
