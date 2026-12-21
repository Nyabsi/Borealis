/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "watchman.h"
#include "config.h"
#include "debug.h"
#include "debug_text.h"
#include "eventlog.h"
#include "factory.h"
#include "fault.h"
#include "fpga_reports.h"
#include "fpga.h"
#include "imu.h"
#include "lep.h"
#include "mapped.h"
#include "msg_router.h"
#include "radio.h"
#include "radio_update.h"
#include "msg_transport_wireless.h"
#include "recovery.h"
#include "schedule.h"
#include "shell.h"
#include "sob.h"
#include "stored_config.h"
#include "identity.h"
#include "usb_manager.h"
#include "userdata.h"
#include "vrc.h"
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "timers.h"
#include "event_groups.h"

/* The USB interrupt only queues a request, so a GET is refused at first
 * and answered when the PC asks again. */
static QueueHandle_t queue;
static EventGroupHandle_t wm_events;
static TaskHandle_t main_task;
static bool wm_suspended __attribute__((unused));

/* wm_events, taken by the main task */
enum {
	SUSPENDED = 4,
	RESUMED = 8
};

/* WM_COMMAND */
enum {
	DO_RESTART = 1,
	DO_BOOTLOADER = 2,
	DO_PARTS = 3
};

/* DO_PARTS, the parts to restart */
enum {
	PART_FPGA = 0x04,
	PART_VRC = 0x08,
	PART_SOB = 0x10,
	PART_USB = 0x20
};

/* SPI flash reading, WM_FLASH_SIZE and WM_FLASH_PIECE */
static bool piece_ready, next_asked;

bool watchman_pass_on(const struct request *r)
{
	msg_flow_on();
	BaseType_t wake = pdFALSE;

	if (!__get_IPSR())
		return xQueueSend(queue, r, 0) == pdTRUE;

	bool ok = xQueueSendFromISR(queue, r, &wake) == pdTRUE;
	portYIELD_FROM_ISR(wake);

	return ok;
}

bool watchman_get_piece(void)
{
	struct request r = { .id = WM_FLASH_PIECE, .iface = 0, .get = 1 },
		       x = { .iface = WM_NEXT_PIECE };
	bool ok = piece_ready;
	if (ok)
		watchman_answer(&r);
	if (!next_asked && watchman_pass_on(&x))
		next_asked = true;
	return ok;
}

static uint16_t log_cursor; /* the record WM_EVENTS gives next */

static uint8_t *fpga_to, fpga_n; /* where the FPGA's answer goes */

static void fpga_reply(uint8_t id, const uint8_t *data, uint8_t n)
{
	(void)id;
	if (data)
		memcpy(fpga_to, data, n);

	fpga_n = n;
}

void watchman_answer(const struct request *r)
{
	uint8_t d[64] = { 0 };
	uint8_t len = 0;

	if (r->iface == 0)
		switch (r->id) {
		case WM_IMU_RANGES:
			/* motion sensor ranges, 0 to 3 */
			d[0] = imu_gyro_code();
			d[1] = imu_accel_code();
			len = 2;
			break;
		case WM_STATUS: { /* at 0 missed edges (never counted), at 8 overflows, at 0x28 flags */
			uint32_t o = lep_overflows();
			memcpy(d + 8, &o, 4);
			d[0x28] = (msg_streaming() ? 1 : 0) |
			          (stored_config_open() ? 8 : 0);
			len = 46;
			break;
		}
		case WM_LIGHTHOUSE:
			d[0] = lep_sync_detecting();
			len = 4;
			break;
		case WM_VERSION:
		case WM_VERSION_LONG:
			len = identity_version_report(d, r->id);
			break;
		case WM_FLASH_SIZE: { /* SPI flash size */
			/* without a chip the last answer is given again */
			static uint32_t size[2];
			bool ok = false;

			if (userdata_begin()) {
				size[0] = 0;
				size[1] = userdata_size();
				ok = size[1] != 0;
			}

			vrc_update_state(!ok);
			memcpy(d, size, len = 8);
			break;
		}
		case WM_FLASH_PIECE: { /* the SPI flash's next 63 bytes */
			const uint8_t *p;
			vrc_update_state(!userdata_piece(&p));
			memcpy(d, p, len = 63);
			break;
		}
		case WM_FPGA_READ:
		case WM_FPGA_SYNC_INPUT:
			fpga_to = d;
			fpga_report_get(r->id, fpga_reply);
			len = fpga_n;
			break;
		case WM_SCHEDULE:
			d[0] = schedule_mode();
			len = 1;
			break;
		case WM_CONFIG_START:
		case WM_CONFIG_PIECE:
			if (r->id == WM_CONFIG_START && stored_config_open())
				stored_config_close();

			stored_config_report(r->id, d);
			len = 63;
			break;
		case WM_DEBUG:
			d[0] = usb_debug_is_on();
			len = 1;
			break;
		case WM_MOTION:
			d[0] = 2;
			d[6] = d[7] = 0x7F;
			len = 63;
			break;
		case WM_TEXT:
			/* kept text as 0, count, text */
			d[1] = (uint8_t)debug_text_read(1, d + 2, 0x3D);
			len = 63;
			break;
		case WM_FACTORY: {
			const uint8_t *a;
			if (!factory_get(&a)) {
				memcpy(d, a, 63);
				len = 63;
			}
			break;
		}
		case WM_MAPPED:
			/* a controller's second processor */
			mapped_read(d + 1, d);
			len = 63;
			break;
		case WM_EVENTS:
			/* event log, six records at a time */
			log_cursor += log_read(d, log_cursor);
			len = 0x3D;
			break;
		case WM_TEXT_WHERE: { /* kept text as 1, size, how much is waiting */
			uint16_t size = debug_text_size(),
				 waiting = debug_text_waiting(1);
			d[0] = 1;
			memcpy(d + 1, &size, 2);
			memcpy(d + 3, &waiting, 2);
			len = 63;
			break;
		}
		case 0x02:
			break;
		default:
			debug_log("WATCHMAN: bad get %d\n", r->id);
			break;
		}
	if (r->radio) {
		radio_reply(d, len);
		return;
	}

	if (len > 0x40)
		ASSERT_FAILED();

	usb_reply(r->iface, r->id, d, len);
}

static void obey(const struct request *r)
{
	if (r->iface == WM_FROM_RADIO) {
		radio_receive();
		return;
	}

	if (r->iface == WM_PAIR) {
		radio_pair();
		return;
	}

	if (r->iface == WM_RADIO_OFF) {
		radio_switch_off();
		return;
	}

	if (r->iface == WM_SUSPEND) {
		wm_suspended = true;
		xEventGroupSetBits(wm_events, SUSPENDED);
		return;
	}

	if (r->iface == WM_NEXT_PIECE) {
		userdata_next();
		next_asked = false;
		piece_ready = true;
		return;
	}

	if (r->iface == WM_RESUME) {
		debug_log("WM: res\n");
		wm_suspended = false;
		xEventGroupSetBits(wm_events, RESUMED);
		return;
	}

	if (r->iface == 0 && msg_route() != ROUTE_USB &&
	    (r->id == WM_FLASH_PIECE || r->id == WM_CONFIG_START ||
	     r->id == WM_CONFIG_PIECE || r->id == WM_FACTORY))
		return;
	if (r->iface == 0 && r->id == WM_START_PAIRING) {
		if (config_int("radio", 0))
			radio_pair();
		return;
	}

	if (r->iface == 0 && r->id == WM_VERSION) {
		debug_log("Keepalive received\n");
		return;
	}

	if (r->iface == 0 && (r->id == WM_IMU_RANGES || r->id == 0x02))
		return;
	if (r->iface == 0 && r->id == WM_COMMAND)
		debug_log("Reset req. received: %02x\n", r->data[1]);
	if (r->iface == 3) { /* a 64-byte message, 1 restart, 5 bootloader */
		if (r->data[1] == 1)
			NVIC_SystemReset();
		if (r->data[1] == 5) {
			usb_stop();
			reset_to_bootloader();
		}
	} else if (r->iface == 0 &&
	           (r->id == WM_CONFIG_START || r->id == WM_CONFIG_PIECE)) {
		if (r->id == WM_CONFIG_START) {
			if (stored_config_open())
				stored_config_close();

			debug_log("Stored Config start: %d\n",
			          r->data[1] << 8 | r->data[2]);
		}

		stored_config_set(r->id, r->data + 1,
		                  r->id == WM_CONFIG_START ? 0 : r->len);
	} else if (r->iface == 0 && r->id == WM_LIGHTHOUSE) {
		lep_sync_detect(r->data[1]);
		sob_set_raw(r->data[1] & 2);
	} else if (r->iface == 0 && r->id == WM_OPTICAL_REPORTS) {
		lep_set_reports(r->data[1]);
	} else if (r->iface == 0 &&
	           (r->id == WM_FPGA_WRITE || r->id == WM_FPGA_READ ||
	            r->id == WM_FPGA_SYNC_INPUT)) {
		fpga_report_set(r->data);
	} else if (r->iface == 0 && r->id == WM_DEBUG) {
		usb_debug_switch(r->data[1]);
	} else if (r->iface == 0 &&
	           r->id == WM_FLASH_SIZE) { /* read the SPI flash from here */
		bool ok =
			userdata_seek((uint32_t)(r->data[1] | r->data[2] << 8 |
			                         r->data[3] << 16));
		userdata_next();
		next_asked = false;
		piece_ready = true;
		vrc_update_state(!ok);
	} else if (r->iface == 0 &&
	           r->id ==
	                   WM_FLASH_PIECE) { /* write 62 bytes of SPI flash where it left off */
		vrc_update_state(!userdata_write(r->data + 1, 0x3E));
		next_asked = piece_ready = false;
	} else if (r->iface == 0 &&
	           r->id == WM_TEXT) { /* type a console command */
		shell_type(r->data + 3, r->data[2] < 61 ? r->data[2] : 61);
	} else if (r->iface == 0 &&
	           r->id ==
	                   WM_SCHEDULE) { /* sensor scheduling off, on or test */
		schedule_set(r->data[1]);
	} else if (r->iface == 0 && r->id == WM_FACTORY) {
		factory_set(r->data + 1);
	} else if (r->iface == 0 &&
	           r->id ==
	                   WM_MAPPED) { /* to a controller's second processor */
		if (r->data[1])
			mapped_write(r->data + 2, r->data[1]);
	} else if (r->iface == 0 &&
	           r->id == WM_EVENTS) { /* event log from its start */
		log_cursor = 0;
	} else if (r->iface == 0 &&
	           r->id == WM_TEXT_WHERE) { /* kept text from its oldest */
		for (uint8_t i = 0; i < 4; i++)
			if ((r->data[1] | r->data[2] << 8) >> i & 1)
				debug_text_rewind(i, 0);
	} else if (r->id == WM_COMMAND) {
		if (r->data[1] == DO_RESTART)
			reset_chip(RESTART_ASKED);
		if (r->data[1] == DO_BOOTLOADER)
			reset_to_bootloader();
		if (r->data[1] == DO_PARTS) {
			uint8_t b = r->data[2];

			debug_log("Subsystems: %02x\n",
			          r->data[2] | r->data[3] << 8);

			if (b & PART_FPGA)
				fpga_reset();
			if (b & PART_VRC)
				vrc_reset();
			if (b & PART_SOB)
				sob_reset();
			if (b & PART_USB) {
				usb_stop();
				usb_start();
			}
		}
	} else if (r->iface == 0) {
		debug_log("WATCHMAN: bad set %d (%d bytes)\n", r->id, r->len);
	}
}

void watchman_radio_isr(uint8_t pin __attribute__((unused)))
{
	struct request r = { .iface = WM_FROM_RADIO };

	radio_poked = true; /* radio updates poll this */
	if (!queue)
		return;

	BaseType_t wake = pdFALSE;
	xQueueSendFromISR(queue, &r, &wake);
	portYIELD_FROM_ISR(wake);
}

void watchman_ask_to_pair(uint32_t arg)
{
	struct request r = { .iface = WM_PAIR };

	(void)arg;
	xQueueSend(queue, &r, 0);
}

void watchman_request_from_radio(const uint8_t *m, uint32_t n)
{
	struct request r = {
		.id = m[0], .get = n == 1, .len = n, .radio = true
	};
	if (n > (m[0] <= 0x7F ? 0x40u : 0x42u))
		ASSERT_FAILED();
	if (m[0] > 0x7F) {
		msg_flow_on();
		vrc_set(m, n, true);
		return;
	}

	if (m[0] == 0x7F)
		return;
	if (r.get && m[0] == WM_FLASH_PIECE) {
		struct request x = { .iface = WM_NEXT_PIECE };

		if (piece_ready)
			watchman_answer(&r);
		if (!next_asked && xQueueSend(queue, &x, 0) == pdTRUE)
			next_asked = true;
		return;
	}

	if (n > 64)
		n = 64;

	memcpy(r.data, m, n);
	msg_flow_on();
	xQueueSend(queue, &r, 0);
}

void watchman_handle(void)
{
	struct request r;
	if (xQueueReceive(queue, &r, 1) != pdTRUE)
		return;
	if (r.get)
		watchman_answer(&r);
	else
		obey(&r);
}

void watchman_make_queue(void)
{
	static StaticQueue_t q;
	static uint8_t space[60 * sizeof(struct request)];
	static StaticEventGroup_t g;

	taskENTER_CRITICAL();

	if (!queue)
		queue = xQueueCreateStatic(60, sizeof(struct request), space,
		                           &q);
	if (!wm_events)
		wm_events = xEventGroupCreateStatic(&g);

	taskEXIT_CRITICAL();
}

void watchman_tell(bool resume)
{
	struct request r = { .iface = resume ? WM_RESUME : WM_SUSPEND };

	FAIL_IF(__get_IPSR());
	watchman_make_queue();
	FAIL_IF(xQueueSend(queue, &r, 0) != pdTRUE);
	FAIL_IF(xTaskGetCurrentTaskHandle() == main_task);
	xEventGroupWaitBits(wm_events, resume ? RESUMED : SUSPENDED, pdTRUE,
	                    pdFALSE, portMAX_DELAY);
}

void watchman_prepare(void)
{
	main_task = xTaskGetCurrentTaskHandle();
	watchman_make_queue();
	usb_drop_stale_connection();
}

void watchman_ask_isr(uint8_t what)
{
	struct request r = { .iface = what == ASK_PAIR ? WM_PAIR :
	                                                 WM_RADIO_OFF };
	BaseType_t wake = pdFALSE;

	if (!queue)
		return;

	xQueueSendFromISR(queue, &r, &wake);
	portYIELD_FROM_ISR(wake);
}
