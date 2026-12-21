/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "factory.h"
#include "bq24297.h"
#include "bq27xxx.h"
#include "debug.h"
#include "debug_text.h"
#include "eventlog.h"
#include "lds.h"
#include "led_policy.h"
#include "radio.h"
#include "radio_test.h"
#include "usb_manager.h"
#include "identity.h"
#include "msg_router.h"
#include "nrf52.h"
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"

/* requests */
enum {
	V_GAUGE = 0,
	V_LED = 1,
	V_VENDOR_DATA = 3,
	V_DTM_START = 4,
	V_FORGET = 5,
	V_BUTTONS = 6,  /* raw readings */
	V_PAD = 7,      /* the trackpad's cells */
	V_CAPSENSE = 9, /* capacitive sensing, raw counts */
	V_CHARGER = 11,
	V_STORE_READ = 12,
	V_STORE_WRITE = 13,
	V_DTM_COMMAND = 14,
	V_TEXT_AGAIN = 15,
	V_MEMORY = 16, /* and calls */
	V_LOG_ERASE = 18
};

/* V_MEMORY, the numbers of bytes written and read have flags */
enum {
	M_COUNT = 0x3F,
	M_OWN = 0x40, /* in our own buffer, or the call's result */
	M_DONE = 0x80,
	M_MOST = 0x30
};

static struct {
	bool waiting; /* a request waits for its answer */
	uint8_t asked[63], answer[63];
	uint8_t result[0x80];  /* from other code, for the answer */
	uint32_t total, given; /* for answers sent in pieces */
} f;

void factory_analog(uint8_t at, uint16_t v)
{
	if (f.waiting && f.asked[1] == V_BUTTONS)
		memcpy(f.result + at, &v, 2);
}

static void radio_result(uint8_t what, const uint8_t *d)
{
	(void)what;
	if (!f.waiting || f.asked[1] != V_DTM_COMMAND)
		return;

	uint16_t response;
	memcpy(&response, d + 1, 2);
	debug_log(
		"Wireless Test Callback.. Cmd Processed: %i, Response: 0x%x (EV: %i, ST: %i)\n",
		d[0], response, response >> 15, response & 1);
	f.result[1] = d[0];
	memcpy(f.result + 2, &response, 2);
	f.result[0] = 1;
}

/* never set, so nobody holds it */
static struct {
	uint32_t owner, since;
} held;

static void memory(uint8_t *q, bool answering)
{
	struct {
		uint8_t args, places, unused[2];
		uint32_t function;
		uint32_t arg[12];
	} own;

	uint32_t now = xTaskGetTickCount(), asker, address, a[7] = { 0 };

	memset(&own, 0, sizeof own);
	memcpy(&asker, q + 8, 4);

	if (answering) {
		if (asker == held.owner && (q[2] & M_DONE))
			held.owner = 0;
		return;
	}

	q[3] &= 0x7F;
	if (held.owner && asker != held.owner && now - held.since < 1000) {
		q[2] &= 0x7F;
		return;
	}

	if (q[0] != 1)
		return;

	memcpy(&address, q + 4, 4);
	uint8_t *p =
		(uint8_t *)(address + ((q[2] & M_OWN) ? (uintptr_t)&own : 0));
	if (q[2] & M_COUNT) {
		if ((q[2] & M_COUNT) > M_MOST)
			q[2] = (q[2] & 0xC0) + M_MOST;

		memcpy(p, q + 12, q[2] & M_COUNT);
	}

	if (own.function && (q[2] & M_OWN)) {
		if (own.args > 7)
			own.args = 7;
		for (uint8_t i = 0; i < own.args; i++)
			a[i] = own.arg[i] +
			       ((own.places >> i & 1) ?
			                (uint32_t)(uintptr_t)own.arg :
			                0);

		uint32_t (*call)(uint32_t, uint32_t, uint32_t, uint32_t,
		                 uint32_t, uint32_t,
		                 uint32_t) = (void *)(uintptr_t)own.function;
		uint32_t *result = &own.arg[own.args ? own.args - 1 : 0];

		*result = call(a[0], a[1], a[2], a[3], a[4], a[5], a[6]);
		if (q[3] & M_OWN)
			p = (uint8_t *)result;
	}

	if (q[3] & M_COUNT) {
		if ((q[3] & M_COUNT) > M_MOST)
			q[3] = (q[3] & 0xC0) + M_MOST;

		memcpy(q + 12, p, q[3] & M_COUNT);
	}

	q[3] |= M_DONE;
}

int factory_set(const uint8_t *r)
{
	uint8_t what = r[1];

	f.waiting = false;

	if (!usb_debug_is_on())
		return 1;
	switch (what) {
	case V_LED: /* no policy until the restart */
		if (r[2] != 3)
			return 1;

		led_factory((uint32_t)(r[3] | r[4] << 8 | r[5] << 16));
		return 0;
	case V_DTM_START:
		return !radio_test_start(0);
	case V_FORGET:
		return !radio_forget();
	case V_DTM_COMMAND:
		f.waiting = true;
		f.result[0] = 0;
		memcpy(f.asked, r, sizeof f.asked);
		radio_test(NRF_DTM_COMMAND, r + 3, 4, radio_result);
		return 0;
	case V_STORE_WRITE: { /* block, offset, bytes */
		uint8_t block[128], n = (uint8_t)(r[2] - 2);
		memset(block, 0xFF, sizeof block);
		lds_read(r[3], r[3], 0, block, sizeof block);

		if (r[4] < sizeof block)
			memcpy(block + r[4], r + 5,
			       n < sizeof block - r[4] ? n :
			                                 sizeof block - r[4]);

		lds_write(r[3], r[3], 0, block, sizeof block);
		return 0;
	}
	case V_TEXT_AGAIN:
		debug_text_rewind(0, 0);
		return 0;
	case V_LOG_ERASE:
		if (r[3])
			log_erase();
		return 0;
	case V_MEMORY:
		f.waiting = true;
		f.given = 0;
		memcpy(f.asked, r, sizeof f.asked);
		f.total = 0;
		memory(f.asked + 3, false);
		return 0;
	case V_GAUGE:
	case V_VENDOR_DATA:
	case V_BUTTONS:
	case V_PAD:
	case 8:
	case 9:
	case 10:
	case V_CHARGER:
	case V_STORE_READ:
	case 0x11:
	case 0x44:
	case 0x45:
	case 0x46:
	case 0x49:
	case 0x4A:
	case 0x4B:
	case 0x4C:
	case 0x4D:
	case 0x4E:
	case 0x51:
	case 0x55:
	case 0x57:
		f.waiting = true;
		f.given = 0;
		memcpy(f.asked, r, sizeof f.asked);
		f.total = 0;
		return 0;
	}

	debug_log("VENDOR: Set Op Unknown (%i)\n", what);
	return 1;
}

int factory_get(const uint8_t **answer)
{
	memcpy(f.answer, f.asked, sizeof f.answer);
	if (!usb_debug_is_on())
		return 1;

	uint8_t what = f.asked[1], a = f.asked[3], b = f.asked[4];
	bool was_waiting = f.waiting;
	f.waiting = false;

	switch (what) {
	case V_GAUGE: /* 30 numbers */
		if (f.answer[2] != 1 || a != 0x3C)
			return 3;

		{
			uint16_t v[30];

			bq27_report(v);
			memcpy(f.result, v, 0x3C);
		}

		memcpy(f.answer + 3, f.result, 0x3C);
		f.answer[2] = 0x3C;
		f.waiting = true;
		break;
	case V_CHARGER:
		if (f.answer[2] != 1 || a != 0x3A)
			return 3;

		bq24_report(f.result);
		memcpy(f.answer + 3, f.result, 0x3A);
		f.answer[2] = 0x3A;
		f.waiting = true;
		break;
	case V_VENDOR_DATA: /* next to the hardware ID */
		if (f.answer[2] != 2)
			return 3;

		f.answer[2] = identity_vendor_data(f.answer + 3,
		                                   a < 0x3C ? a : 0x3C, b);
		break;
	case V_BUTTONS:
		if (f.answer[2] != 1 || a != 10)
			return 3;

		memcpy(f.answer + 3, f.result, 10);
		f.answer[2] = 10;
		f.waiting = true;
		break;
	case V_PAD:
	case 9: { /* a piece at a time */
		uint32_t n = f.total - f.given;
		if (n > 0x3C)
			n = 0x3C;

		memcpy(f.answer + 3, f.result + f.given, n);
		f.answer[2] = (uint8_t)n;
		f.given += n;

		if (!n)
			f.given = f.total = 0;

		f.waiting = true;
		break;
	}
	case V_STORE_READ: { /* bytes, offset, block */
		if (f.answer[2] != 3)
			return 3;

		uint8_t n = a < 0x3C ? a : 0x3C, at = b < 0x80 ? b : 0x80,
			block = f.asked[5];
		if (block >= 0x38)
			return 3;
		if (n > 0x80 - at)
			n = (uint8_t)(0x80 - at);
		if (lds_read(block, block, 0, f.result, 0x80)) {
			memcpy(f.answer + 3, f.result + at, n);
			f.answer[2] = n;
		} else
			f.answer[2] = 0;
		break;
	}
	case V_DTM_COMMAND: /* done, command, response (2 bytes) */
		memcpy(f.answer + 3, f.result, 4);
		f.answer[2] = 4;
		f.waiting = was_waiting && !f.result[0];
		f.result[0] = f.result[1] = 0;
		break;
	case V_MEMORY:
		memory(f.answer + 3, true);
		break;
	case 0x49:
	case 0x4A:
	case 0x4B:
	case 0x4C:
		debug_log("WISCEBridge is disabled\n");
		break;
	case 0x4D:
		break;
	default:
		debug_log("VENDOR: Op Unknown: %d\n", f.answer[1]);
		f.answer[2] = 1;
		f.answer[1] = 0xFF;
	}

	*answer = f.answer;
	return 0;
}

void factory_capsense(const int16_t *grip, uint32_t ngrip, const int16_t *pad,
                      uint32_t npad)
{
	if (!f.waiting || f.asked[1] != V_CAPSENSE || f.total)
		return;

	memcpy(f.result, grip, ngrip * 2);
	memcpy(f.result + ngrip * 2, pad, npad * 2);
	f.total = (ngrip + npad) * 2;
	f.given = 0;
}

void factory_pad(const int16_t *cells, uint32_t n)
{
	if (!f.waiting || f.asked[1] != V_PAD || f.total)
		return;

	f.total = n * 2 > 0x80 ? 0x80 : n * 2;
	memcpy(f.result, cells, f.total);
	f.given = 0;
}
