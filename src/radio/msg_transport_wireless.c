/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "msg_transport_wireless.h"
#include "fault.h"
#include "lep.h"
#include "msg_router.h"
#include "nrf52.h"
#include "radio.h"
#include "vrc.h"
#include <string.h>

static bool takes(uint8_t kind)
{
	return radio_takes(kind, radio_link_ready());
}

static __attribute__((minsize, noinline)) bool pass_on(uint8_t kind,
                                                       const uint8_t *d)
{
	uint8_t m[64];
	const uint8_t *p = d + 8;
	uint8_t n;

	if (!radio_link_ready() || !takes(kind))
		return false;
	if (kind == KIND_BUTTONS)
		n = 0x10;
	else if (kind == KIND_CONTROLLER)
		n = 0x14;
	else if (kind == KIND_MAPPED) {
		n = d[3];
		p = d + 4;
	} else
		return false;

	FAIL_IF(!p || n > 0x3C);
	m[0] = kind;
	memcpy(m + 1, p, n);

	return nrf52_send(NRF_PASS_ON, m, n + 1u);
}

bool radio_send(unsigned channel, const uint8_t *data, uint32_t n)
{
	FAIL_IF(channel == 4);
	if (!radio_ready())
		return false;
	if (channel == MSG_MOTION)
		return nrf52_send(NRF_MOTION, data, 17);
	if (channel == MSG_CONTROLLER) {
		if (data[2] == CONTROLLER_BUTTONS)
			return nrf52_send(NRF_BUTTONS, data + 8, 16);
		if (data[2] == CONTROLLER_BATTERY)
			return nrf52_send(NRF_BATTERY, data + 2, 64);
		if (data[2] == CONTROLLER_FULL)
			return nrf52_send(NRF_CONTROLLER, data + 8, 20);
		if (data[2] == CONTROLLER_MAPPED)
			return pass_on(KIND_MAPPED, data);
		return false;
	}

	if (data[0] == OPTICAL_PULSES)
		return nrf52_send(NRF_PULSES, data + 1, n);
	if (data[0] == OPTICAL_FOUND)
		return nrf52_send(NRF_FOUND, data + 2, n);
	if (data[0] == OPTICAL_HITS) {
		uint16_t count = data[OPTICAL_HITS_MISSED] |
		                 data[OPTICAL_HITS_MISSED + 1] << 8;
		if (count > 0x7FFF)
			count = 0x7FFF;
		return nrf52_send(NRF_HITS, &count, 2);
	}

	return false;
}

bool radio_reply(const uint8_t *data, uint32_t n)
{
	return nrf52_send(NRF_REPORT, data, n);
}

bool radio_reports(uint8_t kind)
{
	return radio_takes(kind, radio_enabled());
}

bool radio_report_kind(uint8_t kind)
{
	return radio_enabled() && nrf52_send(NRF_PASS_ON, &kind, 1);
}
