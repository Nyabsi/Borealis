/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "fpga_load.h"
#include "config.h"
#include "debug.h"
#include "device.h"
#include "flash_regions.h"
#include <string.h>
#include "unzip.h"
#include "utils.h"

uint16_t fpga_design;

static uint16_t design_version(const uint8_t *image, uint32_t n)
{
	static const uint8_t tag[4] = { 'B', 'R', 'L', 'S' };
	static const uint8_t footer[4] = { 0xDE, 0xA1, 0xDE, 0xC0 };

	/* installed, the file keeps its 56 bytes about it, and gets the installer's after them */
	while (n >= 56 + 8 && !memcmp(image + n - 56, footer, sizeof footer))
		n -= 56;
	if (n < 8 || memcmp(image + n - 8, tag, sizeof tag))
		return 0;
	return (uint16_t)(image[n - 4] | image[n - 3] << 8);
}

static uint32_t ice40_image(int8_t h)
{
	static const uint8_t plain[9] = { 0xFF, 0x00, 'L', 'a', 't',
	                                  't',  'i',  'c', 'e' };
	uint8_t *buf = work_area_take(WORK_AREA);
	struct region r;
	uint32_t done;
	int8_t res;

	region_get(R_ICE40, &r);
	if (h == -1)
		goto fail;

	const uint8_t *image = (const uint8_t *)(IFLASH_ADDR + r.offset),
		      *at = image;
	uint32_t left = r.used;
	if (r.offset != 0x44000 || !left || left > 0x14000) {
		debug_log("FPGA: no image\n");
		goto fail;
	}

	fpga_design = design_version(image, left);
	if (fpga_design)
		debug_log("FPGA: Borealis design %u\n", fpga_design);
	if (!memcmp(image, plain, sizeof plain)) {
		debug_log("FPGA: ice40 image\n");
		/* the answer is not looked at */
		device_write(h, 0, left, image, &done);
		work_area_give(buf);
		return 0;
	}

	debug_log("FPGA: ice40 compressed image\n");
	for (;;) {
		uint32_t used = left, n;
		uint8_t *out;

		res = unzip(image, &used, &out, buf, WORK_AREA, &n,
		            at == image);
		at += used;
		left -= used;

		if (res != 0 && res != 1)
			break;

		done = 0;
		/* n is 0 when a design ends on a full 32 KB */
		uint32_t w = n ? device_write(h, 0, n, out, &done) : 0;

		if (res == 1) {
			if (!w) {
				work_area_give(buf);
				return 0;
			}
			break;
		}

		if (w)
			break;
	}

	debug_log("FPGA: unzip error %i\n", res);
fail:
	work_area_give(buf);
	debug_log("FPGA: ice40 cfg fail\n");

	return 1;
}

static __attribute__((noinline)) uint32_t ice40_load(void)
{
	uint8_t extra[8];
	uint32_t r = 1;
	int8_t h = device_open("ice40_cfg");

	if (h != -1) {
		r = device_control(h, ICE40_BEGIN, 0, 0);
		if (!r)
			r = ice40_image(h);
		if (!r) {
			memset(extra, 0xAA, sizeof extra);
			if (device_write(h, 0, sizeof extra, extra, 0))
				r = 1;
		}

		if (!r)
			r = device_control(h, ICE40_END, 0, 0);

		device_close(h);
		if (!r)
			return 0;
	}

	debug_log("FPGA: ice40 cfg fail\n");
	return r;
}

static __attribute__((noinline)) bool configured(void)
{
	if ((uint8_t)config_int("fpga_variant", 1) != 1)
		return false;
	if (!ice40_load())
		return true;

	debug_log("iCE40 config fail\n");
	return false;
}

bool fpga_load(void)
{
	return configured();
}
