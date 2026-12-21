/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "fpga_time.h"
#include "fpga_clock.h"
#include "fpga_driver.h"
#include "imu.h"
#include "spi.h"
#include "FreeRTOS.h"
#include "task.h"

static uint64_t timeline;

uint64_t fpga_extend(uint32_t t, int bits)
{
	uint32_t mask = 0xFFFFFFFFu >> (32 - bits), half = mask >> 1,
		 low = (uint32_t)timeline & mask;
	uint64_t wrap = (uint64_t)mask + 1,
		 v = (timeline & ~(uint64_t)mask) | t;

	if (low < half) {
		if (t > half && t - low > half)
			v -= wrap;
	} else if (low > half) {
		if (t < half && low - t > half)
			v += wrap;
	}

	if (bits == 32 || (int64_t)(timeline - v) < 0)
		timeline = v;
	return v;
}

static int64_t edges_time, hits_time = -1, last_now = -0x100000000;

void fpga_seen_edges(int64_t t)
{
	edges_time = t;
}

void fpga_seen_hits(int64_t t)
{
	hits_time = t;
}

int64_t fpga_now(void)
{
	int64_t t;

	taskENTER_CRITICAL();

	if (fpga_ready() || fpga_demod_ready()) {
		t = edges_time < hits_time ? edges_time : hits_time;
		if (last_now >= t)
			t = last_now;
	} else
		t = last_now = (int64_t)timeline;

	taskEXIT_CRITICAL();
	return t;
}

void fpga_time(uint32_t t)
{
	taskENTER_CRITICAL();
	fpga_extend(t, 32);
	taskEXIT_CRITICAL();
}

/* imu_time() gets the answer */
static uint32_t time_words;

static void time_read(void *arg)
{
	(void)arg;
	fpga_fix_order((uint16_t *)&time_words, 2);
	fpga_clock_set(time_words << 16 | time_words >> 16);
	imu_time(time_words << 16 | time_words >> 16);
}

bool fpga_ask_time(void)
{
	static const uint8_t out[2] = { FR_TIME | FR_READ, 0 };
	static uint8_t in[2];
	static const struct spi_part tx[3] = { { out, 2 },
	                                       { spi_ones, 4 },
	                                       { 0, 0 } },
				     rx[3] = { { in, 2 },
				               { &time_words, 4 },
				               { 0, 0 } };
	return fpga_loaded && spi_queue(SPI_FPGA, rx, tx, time_read, 0);
}
