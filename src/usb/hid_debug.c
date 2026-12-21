/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "hid_debug.h"
#include "debug.h"
#include "shell.h"
#include "usb_manager.h"
#include <string.h>
#include <compiler.h>
#include <delay.h>
#include "conf_usb.h"
#include "usb_protocol.h"
#include "udd.h"

#define PACKET 0x76
#define MOST 0x3E

/* endpoints */
enum {
	EP_IN = 0x82,
	EP_OUT = 0x05
};

static volatile bool ready, sending;
/* a packet is PACKET, length, up to MOST characters; in goes to the PC, out comes from it */
COMPILER_WORD_ALIGNED static uint8_t pkt[64] = { PACKET }, in[64], out[64];
static bool timed_out; /* logged once, until a packet goes again */

static void sent(udd_ep_status_t status, iram_size_t n, udd_ep_id_t ep);

static bool idle(void)
{
	return ready && !sending;
}

static bool push(void) /* call with interrupts off */
{
	if (!ready)
		return false;

	memcpy(in, pkt, 64);
	sending = udd_ep_run(EP_IN, false, in, 64, sent);
	if (!sending)
		return false;

	pkt[1] = 0;
	memset(pkt + 2, 0, MOST);

	return true;
}

static void sent(udd_ep_status_t status, iram_size_t n, udd_ep_id_t ep)
{
	(void)n;
	(void)ep;
	sending = false;

	if (status == UDD_EP_TRANSFER_ABORT) {
		debug_log("USB: hid_debug in abort\n");
		usb_event(USB_ABORTED);
	}

	irqflags_t f = cpu_irq_save();
	if (pkt[1] && idle() && push())
		timed_out = false;

	cpu_irq_restore(f);
}

bool debug_usb_write(const uint8_t *data, uint32_t n)
{
	if (!ready)
		return false;
	while (n) {
		if (pkt[1] == MOST) {
			int tries = timed_out ? 1 : 20;
			while (pkt[1] == MOST && !idle() && --tries)
				portable_delay_cycles(0x35A);
			if (pkt[1] == MOST && !idle() && !tries) {
				if (!timed_out) {
					timed_out = true;
					debug_log(
						"HID Debug Interface timed out\n");
				}

				pkt[1] = 0;
				return false;
			}
		}

		irqflags_t f = cpu_irq_save();
		if (pkt[1] == MOST && push())
			timed_out = false;

		cpu_irq_restore(f);
		uint32_t k = (uint32_t)MOST - pkt[1] < n ?
		                     (uint32_t)MOST - pkt[1] :
		                     n;
		memcpy(pkt + 2 + pkt[1], data, k);
		pkt[1] += k;
		n -= k;
		data += k;

		if (idle()) {
			f = cpu_irq_save();
			if (push())
				timed_out = false;

			cpu_irq_restore(f);
		}
	}

	return true;
}

static struct {
	uint8_t text[256];
	uint8_t in, out;
	uint32_t count;
} keys;

static void received(udd_ep_status_t status, iram_size_t n, udd_ep_id_t ep)
{
	if (status != UDD_EP_TRANSFER_OK) {
		debug_log("USB: hid_debug out abort\n");
		usb_event(USB_ABORTED);
		return;
	}

	if (n == 64 && out[0] == PACKET) {
		/* the PC's count may reach past the packet's end */
		uint8_t k = out[1] < MOST ? out[1] : MOST;
		irqflags_t f = cpu_irq_save();

		for (uint8_t i = 0; i < k; i++)
			keys.text[(uint8_t)(keys.in + i)] = out[2 + i];

		keys.in += k;
		keys.count += k;
		cpu_irq_restore(f);
	}

	udd_ep_run(ep, false, out, 64, received);
	shell_wake(1);
}

bool debug_usb_key(uint8_t *c)
{
	bool got = false;
	irqflags_t f = cpu_irq_save();

	if (keys.count) {
		*c = keys.text[keys.out++];
		keys.count--;
		got = true;
	}

	cpu_irq_restore(f);
	if (keys.count)
		shell_wake(1);
	return got;
}

bool debug_usb_on(void)
{
	debug_log("USB: hid_debug enable\n");
	sending = false;
	ready = true;

	if (udd_ep_run(EP_OUT, false, out, 64, received))
		return true;

	debug_log("USB: hid_debug err\n");
	return false;
}

void debug_usb_off(void)
{
	debug_log("USB: hid_debug disable\n");
	ready = sending = false;
}
