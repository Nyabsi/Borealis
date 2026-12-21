/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "persist.h"
#include "fault.h"

static const struct {
	uint32_t at; /* register * 32 + first bit */
	uint32_t bits;
} values[6] = {
	{ 0 * 32, 32 }, /* 0 the bootloader's "stay in the bootloader" mark */
	{ 1 * 32, 32 }, /* 1 seconds on, for "Prev. uptime" after a restart */
	{ 3 * 32, 4 },  /* 2 why we restarted ourselves */
	{ 4 * 32, 3 },  /* 3 how often the saved update has been tried */
	{ 6 * 32, 32 }, /* 4 the bootloader's note of the reset */
	{ 7 * 32, 32 }, /* 5 the bootloader's version */
};

static uint32_t ones(uint32_t n)
{
	return n >= 32 ? 0xFFFFFFFFu : (1u << n) - 1;
}

static uint32_t reg_get(uint32_t r)
{
	return GPBR->SYS_GPBR[r];
}

static void reg_set(uint32_t r, uint32_t v)
{
	GPBR->SYS_GPBR[r] = v;
}

uint32_t persist_get(uint32_t i)
{
	FAIL_IF(i >= 6);
	uint32_t at = values[i].at, left = values[i].bits, v = 0, shift = 0;
	uint8_t r = (uint8_t)(at >> 5);

	while (left) {
		uint32_t bit = at & 0x1F, n = left < 32 - bit ? left : 32 - bit;

		n &= 0xFFFF;
		v |= shift >= 32 ? 0 : ((reg_get(r) >> bit) & ones(n)) << shift;
		shift = (shift + n) & 0xFFFF;
		left -= n;
		r++;
		at += n;
	}

	return v;
}

void persist_set(uint32_t i, uint32_t v)
{
	FAIL_IF(i >= 6);
	uint32_t at = values[i].at, left = values[i].bits;
	uint8_t r = (uint8_t)(at >> 5);

	while (left) {
		uint32_t bit = at & 0x1F, n = left < 32 - bit ? left : 32 - bit;

		n &= 0xFFFF;
		uint32_t mask = ones(n);
		reg_set(r, (reg_get(r) & ~(mask << bit)) | ((v & mask) << bit));
		v = n >= 32 ? 0 : v >> n;
		r++;
		left -= n;
		at += n;
	}
}
