/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "ice40_cfg.h"
#include "debug.h"
#include "device.h"
#include "fault.h"
#include "pins.h"
#include "spi.h"
#include "FreeRTOS.h"
#include "task.h"

static struct {
	uint8_t started;
	uint8_t busy;   /* pins set up for sending a design */
	uint8_t done;   /* a design was sent and taken */
	uint8_t unused; /* cleared, never read */
	uint8_t spi;    /* SPI device */
	uint8_t reset, creset, cdone, power, select; /* pins */
} s;

static void gpio(uint8_t i)
{
	pin_select(i, false);
	pin_setup(i);
}

static uint32_t start(struct device *d)
{
	FAIL_IF(!d);
	d->state = &s;
	if (s.started)
		return 1;

	s.spi = spi_find("ice40_config");
	s.reset = 29;  /* F_FPGA_RESET */
	s.cdone = 32;  /* F_FPGA_DONE */
	s.creset = 31; /* F_FPGA_CRESET */
	s.power = 30;  /* F_FPGA_POWER */
	s.select = spi_select_pin(s.spi);
	if (s.spi == 0xFF || s.select == 0xFF) {
		debug_log("[FPGA] invalid config\n");
		return 1;
	}

	s.started = 1;
	return 0;
}

static uint32_t open(struct device *d)
{
	FAIL_IF(!d || !d->state);
	if (*(const uint8_t *)d->state != 1)
		return 0x13;
	if (d->opened == 0xFFFFFFFF)
		return 0xF;

	d->opened++;
	return 0;
}

static uint32_t close(struct device *d)
{
	FAIL_IF(!d || !d->state);
	if (*(const uint8_t *)d->state != 1)
		return 0x13;
	if (!d->opened)
		return 0x10;

	d->opened--;
	return 0;
}

static uint32_t read(struct device *d, uint32_t at, uint32_t n, void *to,
                     uint32_t *got)
{
	(void)d;
	(void)at;
	(void)n;
	(void)to;
	(void)got;

	return 1;
}

static uint32_t send(const uint8_t *data, uint32_t n, uint32_t *done)
{
	uint32_t sent = 0;

	FAIL_IF(!data || !n);

	while (n) {
		uint32_t part = n > 256 ? 256 : n;
		const struct spi_part tx[2] = { { data, part }, { 0, 0 } };

		s.unused = 0;
		spi_transfer(s.spi, 0, tx);
		data += part;
		sent += part;
		n -= part;
	}

	if (done)
		*done = sent;
	return 0;
}

static uint32_t write(struct device *d, uint32_t at, uint32_t n,
                      const void *from, uint32_t *done)
{
	(void)at;
	FAIL_IF(!d || !d->state || !n || !from);

	return send(from, n, done);
}

static uint32_t pins(void)
{
	pin_set_dir(s.reset, true);
	pin_set_dir(s.cdone, false);
	pin_set_dir(s.creset, true);
	gpio(s.reset);
	gpio(s.cdone);
	gpio(s.creset);

	if (s.power != 0xFF)
		pin_set_active(s.power, true);

	s.busy = 1;
	return 0;
}

static uint32_t busy(uint8_t *out)
{
	FAIL_IF(!out);
	*out = s.busy;
	return 0;
}

static uint32_t creset(uint32_t on) /* requests 4 and 5 */
{
	if (!s.busy)
		return 1;

	pin_set_active(s.creset, on == 1);
	return 0;
}

static uint32_t reset(uint32_t on) /* requests 6 and 7 */
{
	if (!s.busy)
		return 1;

	pin_set_active(s.reset, on == 1);
	return 0;
}

static uint32_t cdone(uint8_t *out)
{
	FAIL_IF(!out);
	if (!s.busy)
		return 1;

	*out = pin_is_active(s.cdone);
	return 0;
}

static uint32_t begin(struct device *d)
{
	uint8_t taken = 0, set_up = 1;
	uint32_t tries = 16, r = 0x13;

	FAIL_IF(!d || !d->state);
	if (!d->opened)
		goto failed;

	r = 1;
	if (pins())
		goto failed;

	busy(&set_up);
	if (!set_up) {
		r = 0x13;
		goto failed;
	}

	if (s.busy)
		pin_set_active(s.select, true);

	creset(1);
	reset(1);
	vTaskDelay(1 + 1);
	creset(0);
	vTaskDelay(2 + 1);

	for (;;) {
		if (taken == 1) {
			if (!tries)
				break;

			cdone(&taken);
			vTaskDelay(1);
			tries--;
		} else if (taken || !tries)
			break;
		else
			return 0;
	}
failed:
	debug_log("FPGA: config fail %d\n", 1);

	return r;
}

static uint32_t end(struct device *d)
{
	uint8_t taken = 0, set_up = 1;
	uint32_t tries = 16, r = 0x13;

	FAIL_IF(!d || !d->state);
	if (!d->opened)
		goto failed;
	if (s.busy)
		pin_set_active(s.select, false);

	busy(&set_up);
	if (!set_up)
		goto failed;

	r = 1;
	for (;;) {
		if (!taken) {
			if (!tries)
				break;

			cdone(&taken);
			vTaskDelay(1);
			tries--;
		} else if (taken != 1 || !tries)
			break;
		else {
			reset(0);
			s.busy = 0;
			s.done = 1;
			return 0;
		}
	}
failed:
	debug_log("FPGA: config fail %d\n", 2);

	return r;
}

static uint32_t control(struct device *d, uint32_t what, uint32_t n, void *out)
{
	switch (what & 0xFF) {
	case ICE40_PINS:
		return pins();
	case ICE40_FREE:
		s.busy = 0;
		return 0;
	case ICE40_BUSY:
		return n == 4 ? busy(out) : 3;
	case ICE40_DONE:
		if (n != 4)
			return 3;

		FAIL_IF(!out);
		*(uint8_t *)out = s.done;
		return 0;
	case ICE40_CRESET_ON:
		return creset(1);
	case ICE40_CRESET_OFF:
		return creset(0);
	case ICE40_RESET_ON:
		return reset(1);
	case ICE40_RESET_OFF:
		return reset(0);
	case ICE40_BEGIN:
		return begin(d);
	case ICE40_END:
		return end(d);
	}

	ASSERT_FAILED();
	return 1;
}

static uint32_t size(struct device *d, uint32_t *bytes)
{
	FAIL_IF(!d || !d->state || !bytes);
	*bytes = 0x21500;
	return 0;
}

const struct device_driver ice40_driver = { 1,     start, open,    close, read,
                                            write, 0,     control, size,  0 };
