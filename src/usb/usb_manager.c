/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "usb_manager.h"
#include "battery.h"
#include "battery_ti.h"
#include "config.h"
#include "debug.h"
#include "hid_debug.h"
#include "eventlog.h"
#include "fault.h"
#include "inputs.h"
#include "listener.h"
#include "msg_router.h"
#include "pins.h"
#include "recovery.h"
#include "vrc.h"
#include "watchman.h"
#include <pmc.h>
#include <delay.h>
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "conf_usb.h"
#include "usb_protocol.h"
#include "udd.h"
#include "udc.h"
#include "udi_hid.h"
#include "usb_tables.h"

/* a PC is there when it sends start-of-frames */
static volatile bool host;

void sysclk_enable_usb(void)
{
	pmc_disable_pllbck();
	PMC->CKGR_PLLBR = CKGR_PLLBR_MULB(1465 - 1) |
	                  CKGR_PLLBR_PLLBCOUNT(0x3f) | CKGR_PLLBR_PLLBEN(1);

	while (!pmc_is_locked_pllbck()) {
	}

	PMC->PMC_USB = PMC_USB_USBDIV(0) | PMC_USB_USBS;
	PMC->PMC_SCER = PMC_SCER_UDP;
}

void sysclk_disable_usb(void)
{
	PMC->PMC_SCDR = PMC_SCDR_UDP;
}

/* endpoints */
enum {
	EP_MOTION = 0x81,
	EP_OPTICAL = 0x83,
	EP_CONTROLLER = 0x84,
	EP_FROM_PC_1 = 0x02,
	EP_FROM_PC_2 = 0x05
};

/* reply_state */
enum {
	NO_REPLY,
	PREPARING,
	READY
};

#define VRC_FIRST 0x80 /* from this report on, they are vrc.c's */

static uint8_t set_buf[3][64], reply[3][64], out_msg[2][64], last_set[3];
static volatile uint8_t reply_state[3];
static uint32_t asked_at;

bool usb_host(void)
{
	return host;
}

static void set_done(void)
{
	struct request r = { .iface = udd_g_ctrlreq.req.wIndex,
	                     .len = udd_g_ctrlreq.req.wLength };

	r.id = r.iface == 0 || r.iface == 1 ? udd_g_ctrlreq.req.wValue & 0xFF :
	                                      set_buf[2][0];
	last_set[r.iface] = r.id;

	if (r.id >= VRC_FIRST) {
		msg_flow_on();
		vrc_set(set_buf[r.iface], r.len, false);
		return;
	}

	memcpy(r.data, set_buf[r.iface], 64);
	watchman_pass_on(&r);
}

static bool feature_request(void)
{
	uint8_t type = udd_g_ctrlreq.req.wValue >> 8,
		id = udd_g_ctrlreq.req.wValue & 0xFF,
		n = udd_g_ctrlreq.req.wIndex;

	if (n == 0 && type == USB_HID_REPORT_TYPE_INPUT &&
	    !(udd_g_ctrlreq.req.bmRequestType & USB_REQ_DIR_IN))
		debug_log("[usb] hid_imu in err\n");
	if (type != USB_HID_REPORT_TYPE_FEATURE || n > 2)
		return false;
	if (n && udd_g_ctrlreq.req.wLength > 64)
		return false;

	if (udd_g_ctrlreq.req.bRequest == USB_REQ_HID_SET_REPORT) {
		udd_g_ctrlreq.payload = set_buf[n];
		udd_g_ctrlreq.payload_size = 64;
		udd_g_ctrlreq.callback = set_done;

		if (n)
			reply_state[n] = NO_REPLY;
		return n != 2 || vrc_accepting();
	}

	if (n == 2)
		id = last_set[2];

	if (n == 0 && reply_state[0] && reply[0][0] != id) {
		uint32_t ms = (DWT->CYCCNT - asked_at) / (MCK_HZ / 1000);
		if (ms >= (reply_state[0] == PREPARING ? 1000u : 100u))
			reply_state[0] = NO_REPLY;
	}

	if (n == 2 && id >= VRC_FIRST) {
		msg_flow_on();
		vrc_get(id, set_buf[2]);
		udd_g_ctrlreq.payload = set_buf[2];
		udd_g_ctrlreq.payload_size = 64;
		udd_g_ctrlreq.callback = 0;
		reply_state[2] = NO_REPLY;
		return true;
	}

	if (n == 0 && id == WM_FLASH_PIECE) {
		if (!watchman_get_piece())
			return false;

		udd_g_ctrlreq.payload = reply[0];
		udd_g_ctrlreq.payload_size = 64;
		udd_g_ctrlreq.callback = 0;
		reply_state[0] = NO_REPLY;
		return true;
	}

	if (reply_state[n] == NO_REPLY) {
		struct request r = { .id = id, .iface = n, .get = 1 };
		if (watchman_pass_on(&r)) {
			asked_at = DWT->CYCCNT;
			reply_state[n] = PREPARING;
		}
	}

	if (reply_state[n] != READY || (n == 0 && reply[0][0] != id))
		return false;

	udd_g_ctrlreq.payload = reply[n];
	udd_g_ctrlreq.payload_size = 64;
	udd_g_ctrlreq.callback = 0;
	reply_state[n] = NO_REPLY;

	return true;
}

void usb_reply(uint8_t iface, uint8_t id, const uint8_t *d, uint8_t len)
{
	reply[iface][0] = id;
	memcpy(reply[iface] + 1, d, len);
	reply_state[iface] = 2;
}

static void out_received(udd_ep_status_t status, iram_size_t n, udd_ep_id_t ep)
{
	uint8_t *m = out_msg[ep == 5];

	/* an aborted endpoint stops listening */
	if (status != UDD_EP_TRANSFER_OK) {
		usb_event(USB_ABORTED);
		return;
	}

	if (n == 64) {
		struct request r = { .iface = 3, .len = 64 };

		memcpy(r.data, m, 64);
		watchman_pass_on(&r);
	}

	udd_ep_run(ep, false, m, 64, out_received);
}

static int32_t usb_list = -1;

bool usb_listen(void (*f)(uint32_t), uint32_t events)
{
	vTaskSuspendAll();
	if (usb_list == -1)
		usb_list = listener_new();

	xTaskResumeAll();
	return listener_add(usb_list, f, events);
}

__attribute__((noinline)) void usb_event(uint32_t e)
{
	listener_post(usb_list, e);
}

COMPILER_WORD_ALIGNED static uint8_t rate, protocol;
static bool optical_on(void);

static void nothing(void)
{
}

static uint8_t setting0(void)
{
	return 0;
}

/* the debug interface uses the others' receiving endpoints */
static bool debug_on;

bool usb_debug_is_on(void)
{
	return debug_on;
}

/* by MSG_MOTION, MSG_OPTICAL, MSG_CONTROLLER */
static struct {
	volatile bool enabled, idle;
} to_pc[3];

static void sent(udd_ep_status_t status, iram_size_t n, udd_ep_id_t ep)
{
	(void)n;
	to_pc[ep == EP_MOTION  ? MSG_MOTION :
	      ep == EP_OPTICAL ? MSG_OPTICAL :
	                         MSG_CONTROLLER]
		.idle = true;
	if (status == UDD_EP_TRANSFER_ABORT)
		usb_event(USB_ABORTED);
}

bool usb_ep_ready(unsigned channel)
{
	return to_pc[channel].idle && to_pc[channel].enabled;
}

void usb_ep_send(unsigned channel, const void *data, uint32_t n)
{
	static const uint8_t ep[3] = { EP_MOTION, EP_OPTICAL, EP_CONTROLLER };
	static COMPILER_WORD_ALIGNED uint8_t copy[64];
	irqflags_t f = cpu_irq_save();

	if (channel == MSG_CONTROLLER)
		data = memcpy(copy, data, 64);

	to_pc[channel].idle =
		!udd_ep_run(ep[channel], false, (uint8_t *)data, n, sent);
	cpu_irq_restore(f);
}

static void to_pc_set(unsigned channel, bool on)
{
	to_pc[channel].enabled = to_pc[channel].idle = on;
}

static bool imu_on(void)
{
	to_pc_set(MSG_MOTION, true);
	if (debug_on ||
	    udd_ep_run(EP_FROM_PC_1, false, out_msg[0], 64, out_received))
		return true;

	debug_log("[usb] hid_imu err\n");
	return false;
}

static bool controller_on(void)
{
	to_pc_set(MSG_CONTROLLER, true);
	if (!debug_on &&
	    !udd_ep_run(EP_FROM_PC_2, false, out_msg[1], 64, out_received)) {
		debug_log("[usb] hid_controller err\n");
		return false;
	}

	usb_event(USB_CONFIGURED);
	return true;
}

static bool dbg_setup(void)
{
	return udi_hid_setup(&rate, &protocol, (uint8_t *)report_debug,
	                     feature_request);
}

static void off(void)
{
	host = false;
	usb_event(USB_OFF);
}

static void imu_off(void)
{
	to_pc_set(MSG_MOTION, false);
	off();
}

static bool optical_on(void)
{
	to_pc_set(MSG_OPTICAL, true);
	return true;
}

static void controller_off(void)
{
	to_pc_set(MSG_CONTROLLER, false);
	off();
}

static void optical_off(void)
{
	to_pc_set(MSG_OPTICAL, false);
	off();
}

static void dbg_off(void)
{
	debug_usb_off();
	off();
}

static bool imu_setup(void)
{
	return udi_hid_setup(&rate, &protocol,
	                     (uint8_t *)(debug_on ? report_imu_debug :
	                                            report_imu),
	                     feature_request);
}

static bool opt_setup(void)
{
	return udi_hid_setup(&rate, &protocol, (uint8_t *)report_optical,
	                     feature_request);
}

static bool ctl_setup(void)
{
	return udi_hid_setup(&rate, &protocol,
	                     (uint8_t *)(debug_on ? report_controller_debug :
	                                            report_controller),
	                     feature_request);
}

static UDC_DESC_STORAGE udi_api_t imu = { imu_on, imu_off, imu_setup, setting0,
                                          nothing };
static UDC_DESC_STORAGE udi_api_t optical = { optical_on, optical_off,
                                              opt_setup, setting0, nothing };
static UDC_DESC_STORAGE udi_api_t controller = { controller_on, controller_off,
                                                 ctl_setup, setting0, nothing };
static UDC_DESC_STORAGE udi_api_t debug = { debug_usb_on, dbg_off, dbg_setup,
                                            setting0, nothing };
static UDC_DESC_STORAGE udi_api_t *apis[] = { &imu, &optical, &controller,
                                              &debug };

COMPILER_WORD_ALIGNED static UDC_DESC_STORAGE usb_dev_desc_t device_desc = {
	.bLength = sizeof(usb_dev_desc_t),
	.bDescriptorType = USB_DT_DEVICE,
	.bcdUSB = LE16(0x0200),
	.bMaxPacketSize0 = 64,
	.idVendor = LE16(0x28DE),
	.idProduct = LE16(0x2300),
	.bcdDevice = LE16(0x0200),
	.iManufacturer = 1,
	.iProduct = 2,
	.iSerialNumber = 3,
	.bNumConfigurations = 1,
};
static udc_config_speed_t speed = { (usb_conf_desc_t *)config_desc, apis };
UDC_DESC_STORAGE udc_config_t udc_config = { .confdev_lsfs = &device_desc,
                                             .conf_lsfs = &speed };

static volatile bool running;

void usb_start(void)
{
	watchman_make_queue();
	if (running)
		return;

	running = true;
	debug_log("[usb] start\n");
	udc_start();
}

void usb_stop(void)
{
	if (running) {
		running = false;
		debug_log("[usb] stop\n");
		host = false;
		udc_stop();
	}

	uint32_t m = portSET_INTERRUPT_MASK_FROM_ISR();
	MATRIX->CCFG_SYSIO |= 0xC00; /* D+ and D- back to ordinary pins */
	portCLEAR_INTERRUPT_MASK_FROM_ISR(m);
}

void usb_sof(void)
{
	host = true;
}

void usb_suspended(void)
{
	debug_log("[usb] suspend\n");
	host = false;
	usb_event(USB_SUSPENDED);
}

void usb_resumed(void)
{
	debug_log("[usb] resume\n");
	usb_start();
	usb_event(USB_RESUMED);
}

void usb_cable_isr(uint8_t pin __attribute__((unused)))
{
	bool in = usb_power();

	debug_log("[usb] vbus %d\n", in);

	if (!in)
		usb_stop();

	usb_event(in ? USB_PLUGGED : USB_UNPLUGGED);
}

void usb_debug_switch(bool on)
{
	if (on == debug_on)
		return;

	debug_log("USB: debug interface %s (%d)\n", on ? "ON" : "OFF", running);
	bool was = running;
	if (was)
		usb_stop();

	debug_on = on;
	if (on) {
		log_event(LOG_DEBUG_ON);
		speed.desc = (usb_conf_desc_t *)config_desc_debug;
	}

	if (!was)
		return;
	if (!on)
		reset_chip(RESTART_ASKED);

	config_set("debug", 1);
	usb_start();
}

void usb_drop_stale_connection(void)
{
	/* to reach its registers */
	pmc_enable_periph_clk(ID_UDP);

	if (!(UDP->UDP_TXVC & UDP_TXVC_PUON))
		return;

	debug_log(
		"[usb] still connected from before a restart: leaving the bus\n");
	UDP->UDP_TXVC = (UDP->UDP_TXVC & ~UDP_TXVC_PUON) | UDP_TXVC_TXVDIS;
	/* no vTaskDelay, the power task would switch USB on */
	delay_ms(100);
}

/* string 2 is the product's name */
static char product[17] = "LHR";

bool usb_extra_string(void)
{
	static COMPILER_WORD_ALIGNED struct {
		uint8_t length, type;
		le16_t text[16];
	} d;

	if ((udd_g_ctrlreq.req.wValue & 0xFF) != 2)
		return false;

	uint8_t n = (uint8_t)strnlen(product, 16);
	if (!n)
		return true;
	for (uint8_t i = 0; i < n; i++)
		d.text[i] = cpu_to_le16((uint8_t)product[i]);

	d.length = 2 + 2 * n;
	d.type = USB_DT_STRING;
	udd_set_setup_payload((uint8_t *)&d, d.length);

	return true;
}

void usb_start_if_pc(void)
{
	/* a TI charger uses the data lines to tell a PC from an adapter */
	if (!battery_ti_on() || ((battery_ti_gave_up() || battery_ti_host()) &&
	                         battery_ti_power_good()))
		usb_start();
}

#define BATTERY_SOURCE                                          \
	(BATTERY_CHARGING | BATTERY_POWER_GOOD | BATTERY_HOST | \
	 BATTERY_ADAPTER | BATTERY_SOURCE_UNKNOWN)

static void battery_changed(uint32_t what)
{
	FAIL_IF(!(what & BATTERY_SOURCE));
	usb_start_if_pc();
}

void usb_init(void)
{
	debug_log("[usb] init\n");
	if (config_has("product_name"))
		strncpy(product, config_text("product_name"), 16);

	usb_debug_switch(config_int("debug", 0) != 0);
	if ((uint8_t)board_place(F_CABLE) == 0xFF)
		ASSERT_FAILED();

	vTaskSuspendAll();
	if (usb_list == -1)
		usb_list = listener_new();

	xTaskResumeAll();
	pin_enable_irq(PIN_CABLE, usb_cable_isr);

	if (battery_ti_on()) {
		battery_on_event(battery_changed, BATTERY_SOURCE);
		usb_start_if_pc();
	} else
		usb_start();
}
