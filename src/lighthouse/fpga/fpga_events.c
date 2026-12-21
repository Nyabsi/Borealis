/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "fpga_events.h"
#include "fault.h"
#include "fpga_driver.h"
#include "fpga_time.h"
#include "lep.h"
#include "spi.h"

void fpga_events_read(bool demod_first);

#define RECORD 10 /* bytes */
#define HIT 12
#define AT_ONCE 20
#define ENDS_EARLY 538 /* from this version, an empty record is the last */

/* a record's first word, with 12 bits of time */
enum {
	RESET = 0x8000,
	HAS_HIGH = 0x4000,
	HAS_LOW = 0x2000,
	HAS_OTHER = 0x1000
};

static volatile bool busy;

bool fpga_events_busy(void)
{
	return busy;
}

static uint32_t buffer[60];
static uint32_t length; /* in bytes */

static bool record(const uint16_t *w)
{
	uint16_t flags = w[0] & 0xF000, other = 0;
	uint32_t bits = 0, mask = 0;
	bool reset = w[0] & RESET;
	int i = 2;

	if (flags & HAS_HIGH) {
		bits = (uint32_t)w[i++] << 16;
		mask = 0xFFFF0000;
	}

	if (flags & HAS_LOW) {
		bits |= w[i++];
		mask |= 0xFFFF;
	}

	if (flags & HAS_OTHER)
		other = w[i];

	uint64_t t = fpga_extend((uint32_t)(w[0] & 0xFFF) << 16 | w[1], 28);
	fpga_seen_edges(t);

	if (!(reset ? bits : mask) && !other)
		return false;

	lep_edges(t, bits, mask, other, reset);
	return true;
}

static void events_read(void *arg)
{
	uint16_t *w = (uint16_t *)buffer;

	(void)arg;
	fpga_fix_order(w, length / 2);

	for (uint32_t k = 0; k < length; k += RECORD, w += RECORD / 2)
		if (!record(w) && fpga_version() >= ENDS_EARLY)
			break;

	fpga_events_read(true);
}

static void demod_read(void *arg)
{
	const uint32_t *p = buffer;

	(void)arg;
	fpga_fix_order((uint16_t *)buffer, length / 2);

	for (uint32_t k = 0; k < length; k += HIT, p += 3) {
		uint32_t a = p[0] << 16 | p[0] >> 16,
			 b = p[1] << 16 | p[1] >> 16,
			 c = p[2] << 16 | p[2] >> 16;
		if (!c) {
			if (fpga_version() >= ENDS_EARLY)
				break;
			else
				continue;
		}

		int64_t t = fpga_extend(a & 0xFFFFFF, 24);
		fpga_seen_hits(t);
		lep_demod(t, b, c, (a >> 24) & 0x1F, (a >> 29) & 1);
	}

	fpga_events_read(false);
}

void fpga_events_read(bool demod_first)
{
	static const uint8_t out[2] = { FR_DEMOD | FR_READ, 0 };
	static uint8_t in[2];
	static struct spi_part tx[3], rx[3];
	bool d = fpga_demod_ready(), ok = false;

	if (!(d && demod_first) && fpga_ready()) {
		busy = true;
		length = RECORD * (fpga_multi ? AT_ONCE : 1);
		FAIL_IF(length > sizeof buffer);
		rx[0] = (struct spi_part){ buffer, length };
		rx[1] = (struct spi_part){ 0, 0 };
		ok = spi_queue(SPI_FPGA, rx, 0, events_read, 0);
	} else if (d) {
		busy = true;
		length = HIT * (fpga_multi ? AT_ONCE : 1);
		FAIL_IF(length > sizeof buffer);
		tx[0] = (struct spi_part){ out, 2 };
		tx[1] = (struct spi_part){ spi_ones, length };
		tx[2] = (struct spi_part){ 0, 0 };
		rx[0] = (struct spi_part){ in, 2 };
		rx[1] = (struct spi_part){ buffer, length };
		rx[2] = (struct spi_part){ 0, 0 };
		ok = spi_queue(SPI_FPGA, rx, tx, demod_read, 0);
	}

	if (!ok)
		busy = false;
}
