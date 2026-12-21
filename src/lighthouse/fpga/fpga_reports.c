/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "fpga_reports.h"
#include "debug.h"
#include "fault.h"
#include "fpga_config.h"
#include "fpga_driver.h"
#include "watchman.h"

static struct {
	uint8_t reg;
	uint16_t value;
} __attribute__((packed)) peek;

static uint8_t sync_input;

__attribute__((minsize, noinline)) bool fpga_report_set(const uint8_t *r)
{
	uint8_t y[22];
	uint16_t v;

	switch (r[0]) {
	case WM_FPGA_WRITE:
		if (!fpga_loaded)
			return false;

		fpga_reg_write(r[1], (uint16_t)(r[2] | r[3] << 8));
		return true;
	case WM_FPGA_READ:
		peek.reg = r[1];
		if (fpga_reg_read(r[1], &v, 1)) {
			peek.value = v;
			return true;
		}

		peek.reg = 0xFF;
		peek.value = 0;
		return false;
	case WM_FPGA_SYNC_INPUT:
		if (!fpga_routing_read(y))
			return false;

		y[0x14] = r[1] & 15;
		y[0x15] = r[1] & 15;
		return fpga_routing_write(y);
	}

	debug_log("FPGA: bad set %d\n", r[0]);
	return false;
}

__attribute__((minsize, noinline)) bool
fpga_report_get(uint8_t id, void (*reply)(uint8_t, const uint8_t *, uint8_t))
{
	const uint8_t *data = 0;
	uint8_t n = 0, y[22];
	bool ok = false;

	if (id == WM_FPGA_READ) {
		data = (const uint8_t *)&peek;
		n = 3;
		ok = true;
	} else if (id == WM_FPGA_SYNC_INPUT) {
		if (fpga_routing_read(y)) {
			sync_input = y[0x14];
			data = &sync_input;
			n = 1;
			ok = true;
		}
	} else
		debug_log("FPGA: bad get %d\n", id);

	FAIL_IF(!reply);
	reply(id, data, n);

	return ok;
}
