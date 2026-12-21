/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "spiflash.h"
#include "debug.h"
#include "device.h"
#include "fault.h"
#include "pins.h"
#include "spi.h"
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

/* the chips' commands */
enum {
	PROGRAM = 0x02,
	READ = 0x03,
	FORBID_WRITING = 0x04,
	READ_STATUS = 0x05,
	ALLOW_WRITING = 0x06,
	ERASE_SECTOR = 0x20,
	READ_ID = 0x9F,
	ERASE_ALL = 0xC7
};

/* status */
enum {
	BUSY = 0x01,
	WRITABLE = 0x02
};

/* for control() */
enum {
	ALLOW = 0,
	FORBID = 1,
	LONG_ID = 2
};

/* ID, bytes, page, sector; the first means "none" */
static const struct {
	uint8_t id[4];
	uint32_t size;
	uint16_t page, sector;
} chips[7] = {
	{ { 0 }, 0, 0, 0 },
	{ { 0x20, 0xBA, 0x16 }, 0x400000, 256, 4096 },
	{ { 0xEF, 0x40, 0x16 }, 0x400000, 256, 4096 },
	{ { 0xEF, 0x60, 0x16 }, 0x400000, 256, 4096 },
	{ { 0xEF, 0x40, 0x17 }, 0x800000, 256, 4096 },
	{ { 0x9D, 0x40, 0x16 }, 0x400000, 256, 4096 },
	{ { 0xC2, 0x25, 0x36 }, 0x400000, 256, 4096 },
};

static struct {
	uint32_t base; /* always 0 */
	bool writable;
	uint16_t pages;
	uint8_t chip; /* index into chips[], 0 for none */
	StaticSemaphore_t space;
	SemaphoreHandle_t lock;
} f;

/* set only after start() has looked for the chip */
static uint8_t pin = PIN_NONE, spi = 0;
static uint32_t left;

static uint32_t send(const uint8_t *bytes, uint32_t n)
{
	const struct spi_part tx[2] = { { bytes, n }, { 0, 0 } };

	return spi_transfer_code(spi, 0, tx);
}

static uint32_t exchange(uint8_t *rx, const uint8_t *tx, uint32_t n)
{
	const struct spi_part r[2] = { { rx, n }, { 0, 0 } },
			      t[2] = { { tx, n }, { 0, 0 } };
	return spi_transfer_code(spi, r, t);
}

static uint8_t status(void)
{
	const uint8_t tx[4] = { READ_STATUS };
	uint8_t rx[4] = { 0 };

	exchange(rx, tx, 2);

	return rx[1];
}

static void wait_done(void)
{
	while (status() & BUSY)
		vTaskDelay(10);
}

static uint8_t find(void)
{
	const uint8_t tx[4] = { READ_ID };
	uint8_t rx[4] = { 0 };

	if (exchange(rx, tx, 4) == 0)
		for (uint8_t i = 0; i < 7; i++)
			if (!memcmp(rx + 1, chips[i].id, 3))
				return i;

	debug_log("SPI_FLASH: Device ID not supported!\n");
	return 0;
}

static bool take(void)
{
	return xSemaphoreTakeRecursive(f.lock, 10) == pdTRUE;
}

static void give(void)
{
	xSemaphoreGiveRecursive(f.lock);
}

static uint32_t control(struct device *d, uint32_t what, uint32_t n, void *out)
{
	uint32_t r = 0;
	uint8_t c;

	FAIL_IF(!d || !d->state);
	if (!f.chip)
		return 1;
	if (!take())
		return 1;
	switch (what) {
	case ALLOW:
		c = ALLOW_WRITING;
		if ((r = send(&c, 1)) != 0)
			break;

		f.writable = true;
		if (!(status() & WRITABLE)) {
			r = 8;
			f.writable = false;
		}
		break;
	case FORBID:
		if (!f.writable)
			break;

		c = FORBID_WRITING;
		if ((r = send(&c, 1)) != 0)
			break;

		f.writable = false;
		if (status() & WRITABLE) {
			r = 8;
			f.writable = true;
		}
		break;
	case LONG_ID: {
		uint8_t tx[0x18] = { READ_ID }, rx[0x18];

		if ((r = exchange(rx, tx, 0x15)) != 0)
			break;

		FAIL_IF(n < 0xE);
		memcpy(out, rx + 7, 0xE);
		break;
	}
	default:
		r = 3;
	}

	give();
	return r;
}

static uint32_t open(struct device *d)
{
	FAIL_IF(!d || !d->state);
	if (!d->opened && pin != PIN_NONE)
		pin_set_active(pin, true);

	f.chip = find();
	if (!f.chip)
		return 1;

	f.pages = (uint16_t)(chips[f.chip].size / chips[f.chip].page);
	if (++d->opened == 0 && pin != PIN_NONE)
		pin_set_active(pin, true);
	return 0;
}

static uint32_t close(struct device *d)
{
	uint32_t r = 0;

	FAIL_IF(!d || !d->state);
	f.writable = false;

	if (!d->opened)
		r = 8;
	else if (--d->opened)
		return 0;
	if (pin != PIN_NONE)
		pin_set_active(pin, false);
	return r;
}

static uint32_t start(struct device *d)
{
	FAIL_IF(!d);
	d->state = &f;
	memset(&f, 0, sizeof f);
	f.lock = xSemaphoreCreateRecursiveMutexStatic(&f.space);
	FAIL_IF(!f.lock);
	open(d);
	f.writable = false;
	spi = SPI_FLASH;
	pin = 10; /* no output on this board, so switching it does nothing */
	return 0;
}

static uint32_t erase_all(struct device *d)
{
	uint32_t r;
	uint8_t c = ERASE_ALL;
	bool mine;

	FAIL_IF(!d || !d->state);
	mine = take();
	if (!mine)
		r = 1;
	else if (control(d, ALLOW, 0, 0))
		r = 8;
	else if ((r = send(&c, 1)) == 0) {
		if (status() & BUSY)
			wait_done();
		else
			r = 8; /* should be busy now */
	}

	control(d, FORBID, 0, 0);
	if (mine)
		give();
	return r;
}

static uint32_t erase(struct device *d, uint32_t at, uint32_t n, uint32_t *done)
{
	FAIL_IF(!d || !d->state);
	if (!f.chip)
		return 1;

	uint32_t sector = chips[f.chip].sector,
		 sectors = n / sector + (n % sector ? 1 : 0),
		 size = chips[f.chip].size;
	bool mine = take();

	if (mine && n <= size && size) {
		if (n == size)
			erase_all(d);
		else {
			uint32_t addr = f.base + at;
			uint8_t c[4] = { ERASE_SECTOR };

			left = sector * sectors;
			FAIL_IF(addr >= size || (addr & (sector - 1)));

			for (; left; left -= sector, addr += sector) {
				if (control(d, ALLOW, 0, 0))
					goto out;

				c[1] = (uint8_t)(addr >> 16);
				c[2] = (uint8_t)(addr >> 8);
				c[3] = (uint8_t)addr;

				if (send(c, 4))
					goto out;

				wait_done();
			}

			wait_done();
		}
	}
out:;
	uint32_t r = control(d, FORBID, 0, 0);
	if (mine)
		give();
	if (done)
		*done = r ? 0 : n;
	return r;
}

static uint32_t read(struct device *d, uint32_t at, uint32_t n, void *to,
                     uint32_t *got)
{
	uint32_t r = 0;
	uint8_t *p = to;

	FAIL_IF(!d || !d->state);
	if (!f.chip)
		return 1;

	uint32_t addr = f.base + at, last = chips[f.chip].size - 1;
	if (!take())
		r = 1;
	else {
		left = n;
		if (addr < f.base || addr + n - 1 > last) {
			debug_log(
				"%s read [0x%x .. 0x%x] out of bounds [0x%x .. 0x%x]\r\n",
				d->name, (unsigned)addr, (unsigned)(addr + n),
				(unsigned)f.base, (unsigned)last);
			r = 3;
		} else
			while (left) {
				uint32_t part = left > 0xFF ? 0x100 : left;
				uint8_t c[4] = { READ, (uint8_t)(addr >> 16),
				                 (uint8_t)(addr >> 8),
				                 (uint8_t)addr },
					skipped[4];
				const struct spi_part tx[3] = { { c, 4 },
				                                { p, part },
				                                { 0, 0 } },
						      rx[3] = { { skipped, 4 },
						                { p, part },
						                { 0, 0 } };
				r = spi_transfer_code(spi, rx, tx);
				left -= part;
				addr += part;
				p += part;
			}
		give();
	}

	if (got)
		*got = r ? 0 : n;
	return r;
}

static uint32_t write(struct device *d, uint32_t at, uint32_t n,
                      const void *from, uint32_t *done)
{
	uint32_t r = 0;
	const uint8_t *p = from;
	bool mine;

	FAIL_IF(!d || !d->state);
	if (!f.chip)
		return 1;

	uint32_t last = chips[f.chip].size - 1;
	mine = take();
	if (!mine)
		r = 1;
	else {
		left = n;
		if (at < f.base || at + n - 1 > last) {
			debug_log(
				"%s write [0x%x .. 0x%x] out of bounds [0x%x .. 0x%x]\r\n",
				d->name, (unsigned)at, (unsigned)(at + n),
				(unsigned)f.base, (unsigned)last);
			r = 3;
		} else {
			while (left) {
				if (control(d, ALLOW, 0, 0)) {
					r = 8;
					break;
				}

				uint32_t part = left > 0xFF ? 0x100 : left,
					 room = chips[f.chip].page -
					        (at & 0xFF);
				uint8_t c[4] = { PROGRAM, (uint8_t)(at >> 16),
				                 (uint8_t)(at >> 8),
				                 (uint8_t)at };

				if (room >= part)
					room = part;

				const struct spi_part tx[3] = { { c, 4 },
				                                { p, room },
				                                { 0, 0 } };
				spi_transfer(spi, 0, tx);
				wait_done();
				left -= room;
				at += room;
				p += room;
			}

			if (!r)
				wait_done();
		}
	}

	control(d, FORBID, 0, 0);
	if (mine)
		give();
	if (done)
		*done = r ? 0 : n;
	return r;
}

static uint32_t size(struct device *d, uint32_t *bytes)
{
	FAIL_IF(!d || !d->state);
	*bytes = chips[f.chip].size;
	return 0;
}

const struct device_driver spiflash_driver = { 1,    start, open,  close,
                                               read, write, erase, control,
                                               size, 0 };
