/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "flash.h"
#include "debug.h"
#include "device.h"
#include "fault.h"
#include <flash_efc.h>
#include <string.h>
#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

/* offset that means the chip's user signature */
#define SIGNATURE 0xC0FFEEEEu

static struct {
	uint8_t started;
	uint32_t base;
	uint32_t about[8]; /* the chip's description of its flash */
	uint32_t page;     /* bytes in one */
	uint32_t all;      /* how many the chip has */
	uint32_t pages;    /* how many are used, all of them */
	uint8_t unlocked;
	StaticSemaphore_t mem;
	SemaphoreHandle_t lock; /* recursive, an erasing write takes it twice */
	uint32_t erased;        /* bytes the last erase did */
	uint32_t code;          /* why the last write failed */
} st;

/* a sector, while part of it is erased */
static uint8_t keep[0x2000] __attribute__((aligned(4)));
static struct device *self;

void flash_start(void)
{
}

static void cache_empty(void)
{
	CMCC->CMCC_CTRL = 0;
	while (CMCC->CMCC_SR & 1u) {
	}

	CMCC->CMCC_MAINT0 |= 1u;
	if (CMCC->CMCC_SR != 1)
		CMCC->CMCC_CTRL |= 1u;
}

static uint32_t control(struct device *d, uint32_t what, uint32_t n, void *out)
{
	FAIL_IF(!d || !d->state);
	if (what > FLASH_ADDRESS)
		return 3;
	if (!out || !n)
		return 3;
	if (what == FLASH_UNLOCK) {
		uint8_t on = *(const uint8_t *)out;
		uint32_t a = 0, b = 0, last = st.base + st.pages * st.page - 1;
		if (on ? flash_unlock(st.base, last, &a, &b) :
		         flash_lock(st.base, last, &a, &b))
			return 8;

		st.unlocked = on;
		return 0;
	}

	if (n < 4)
		return 3;

	uint32_t *v = out;
	*v = what == FLASH_ERASES ? st.page << 4 :
	     what == FLASH_WRITES ? 0x200 :
	                            *v + st.base;
	return 0;
}

static void unlock(struct device *d)
{
	uint8_t on = 1;

	if (!st.unlocked)
		control(d, FLASH_UNLOCK, 1, &on);
}

__attribute__((noinline)) bool flash_save_erase(uint32_t addr, uint32_t n)
{
	while (n) {
		uint32_t sector = st.page << 4, at = addr % sector,
			 part = sector - at;
		if (part > n)
			part = n;

		addr -= at;
		if (part != sector) {
			memcpy(keep, (const void *)addr, sizeof keep);
			memset(keep + at, 0xFF, part);
		}

		if (flash_erase_page(addr, IFLASH_ERASE_PAGES_16) !=
		    FLASH_RC_OK)
			return false;
		if (part != sector) {
			uint32_t e = flash_write(addr, keep, sizeof keep, 0);

			cache_empty();

			if (e)
				return false;
		}

		n -= part;
		addr += sector;
		st.erased += part;
	}

	return true;
}

static uint32_t erase(struct device *d, uint32_t at, uint32_t n, uint32_t *done)
{
	FAIL_IF(!d || !d->state);
	uint32_t addr = st.base + at, end = st.base + st.pages * st.page, r = 0,
		 count = 0;
	if (xSemaphoreTakeRecursive(st.lock, 10) != pdTRUE)
		r = 1;
	else {
		unlock(d);
		if (addr < st.base || addr + n > end) {
			debug_log(
				"%s erase [0x%x .. 0x%x] out of bounds [0x%x .. 0x%x]\n",
				d->name, (unsigned)addr, (unsigned)(addr + n),
				(unsigned)st.base, (unsigned)end);
			r = 3;
		} else if (n) {
			st.erased = 0;
			if (flash_save_erase(addr, n))
				count = n;
			else {
				count = st.erased;
				r = 8;
			}
		}

		xSemaphoreGiveRecursive(st.lock);
	}

	if (r)
		debug_log("Error erasing flash - %i\n", (int)r);
	if (done)
		*done = count;

	st.unlocked = 0;
	return r;
}

__attribute__((noinline)) bool flash_save(uint32_t addr, const void *data,
                                          uint32_t n)
{
	for (uint32_t i = 0; i < n; i += 4) {
		if (*(const volatile uint32_t *)(addr + i) == 0xFFFFFFFF)
			continue;

		uint32_t erased = 0;
		st.code = erase(self, addr - st.base, n, &erased);
		if (st.code)
			return false;
		if (erased != n) {
			st.code = 1;
			return false;
		}
		break;
	}

	st.code = 1;
	uint32_t e = flash_write(addr, data, n, 0);
	cache_empty();

	return !e;
}

static uint32_t signature_write(struct device *d, uint32_t at, uint32_t n,
                                const void *from, uint32_t *done)
{
	uint32_t r = 0;

	FAIL_IF(!d || !d->state);
	FAIL_IF(at != SIGNATURE);
	FAIL_IF(n & 3);
	unlock(d);
	flash_erase_user_signature();
	uint32_t e = flash_write_user_signature(from, n >> 2);
	cache_empty();

	if (e) {
		r = 8;
		debug_log("%s: write fail: %d\n", d->name, (int)e);
		n = 0;
	}

	if (done)
		*done = n;
	return r;
}

static uint32_t write(struct device *d, uint32_t at, uint32_t n,
                      const void *from, uint32_t *done)
{
	FAIL_IF(!d || !d->state);
	const uint8_t *in = from;
	uint32_t r = 0, count = 0;
	unlock(d);

	if (at == SIGNATURE)
		return signature_write(d, at, n, from, done);

	uint32_t addr = st.base + at;
	if (xSemaphoreTakeRecursive(st.lock, 10) != pdTRUE)
		r = 1;
	else {
		uint8_t word[8];

		r = 1;

		do {
			if (addr & 7) {
				uint32_t off = addr & 7,
					 part = 8 - off < n ? 8 - off :
					                      n & 0xFF;
				addr -= off;
				memcpy(word, (const void *)addr, 8);
				memcpy(word + off, in, part);

				if (!flash_save(addr, word, 8)) {
					r = st.code;
					break;
				}

				in += part;
				n -= part;
				count = part;
				addr += 8;
			}

			uint32_t tail = n & 7;
			n -= tail;
			uint32_t last = addr + n;
			memcpy(word, (const void *)last, 8);
			memcpy(word, in + n, tail);

			if (!flash_save(addr, in, n)) {
				r = st.code;
				break;
			}

			count += n;
			if (tail) {
				if (!flash_save(last, word, 8)) {
					r = st.code;
					break;
				}

				count += tail;
			}

			r = 0;
		} while (0);
		xSemaphoreGiveRecursive(st.lock);
	}

	if (r)
		debug_log("%s: write fail\n", d->name);
	if (done)
		*done = count;

	st.unlocked = 0;
	return r;
}

static uint32_t signature_read(struct device *d, uint32_t at, uint32_t n,
                               void *to, uint32_t *got)
{
	FAIL_IF(!d || !d->state);
	FAIL_IF(at != SIGNATURE);
	FAIL_IF(n & 3);
	memset(to, 0, n);
	taskENTER_CRITICAL();
	CMCC->CMCC_CTRL = 0;
	uint32_t e = flash_read_user_signature(to, n >> 2);

	if (CMCC->CMCC_SR != 1)
		CMCC->CMCC_CTRL |= 1u;

	taskEXIT_CRITICAL();
	if (e) {
		debug_log("%s: read fail: %d\n", d->name, (int)e);
		n = 0;
	}

	if (got)
		*got = n;
	return 0;
}

static uint32_t read(struct device *d, uint32_t at, uint32_t n, void *to,
                     uint32_t *got)
{
	FAIL_IF(!d || !d->state);
	if (at == SIGNATURE)
		return signature_read(d, at, n, to, got);

	uint32_t addr = st.base + at, end = st.base + st.pages * st.page;
	if (addr < st.base || addr + n > end) {
		debug_log(
			"%s read [0x%x .. 0x%x] out of bounds [0x%x .. 0x%x]\n",
			d->name, (unsigned)addr, (unsigned)(addr + n),
			(unsigned)st.base, (unsigned)end);
		if (got)
			*got = 0;
		return 3;
	}

	memcpy(to, (const void *)addr, n);
	if (got)
		*got = n;
	return 0;
}

static uint32_t open(struct device *d)
{
	FAIL_IF(!d || !d->state);
	if (!st.started)
		return 4;

	d->opened++;
	return 0;
}

static uint32_t close(struct device *d)
{
	FAIL_IF(!d || !d->state);
	st.unlocked = 0;
	d->opened--;

	return 0;
}

static uint32_t size(struct device *d, uint32_t *bytes)
{
	FAIL_IF(!d || !d->state || !bytes);
	*bytes = st.pages * st.page;
	return 0;
}

uint32_t flash_mcu_start(struct device *d)
{
	FAIL_IF(!d);
	FAIL_IF(st.started);
	d->state = &st;
	self = d;
	memset(&st, 0, sizeof st);
	st.lock = xSemaphoreCreateRecursiveMutexStatic(&st.mem);
	FAIL_IF(!st.lock);
	flash_init(FLASH_ACCESS_MODE_128, 5);
	flash_get_descriptor(IFLASH_ADDR, st.about, 8);
	st.base = d->base;
	st.all = flash_get_page_count(st.about);
	st.page = st.about[2];
	st.pages = st.all;
	debug_log("[ %s ] %d KB (%d * %d bytes, %d pages reserved) @ 0x%08x\n",
	          d->name, (int)(st.all * st.page >> 10), (int)st.all,
	          (int)st.page, (int)(st.all - st.pages), (unsigned)st.base);
	st.started = 1;

	return 0;
}

const struct device_driver flash_mcu_driver = {
	1, flash_mcu_start, open, close, read, write, erase, control, size, 0
};
