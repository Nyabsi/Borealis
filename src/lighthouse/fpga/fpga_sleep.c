/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "fpga_sleep.h"
#include "board_def.h"
#include "fpga_driver.h"
#include "fpga_load.h"
#include "lep.h"
#include "spi.h"

#define SLEEP 0x1B

static struct order {
	uint8_t to[2];
	uint16_t words[3];
	struct spi_part parts[3];
	volatile bool busy;
} orders[2];

static void sent(void *arg)
{
	((struct order *)arg)->busy = false;
}

bool fpga_can_sleep(uint8_t sensor)
{
	if (!fpga_loaded)
		return false;

	/* a TS4231 with Valve's design, a TS4631 with a patched one */
	if (sensor == SENSOR_TS4231)
		return !fpga_design && fpga_version() >= FPGA_SLEEPS_FROM;
#ifdef BOARD_SLEEP_DESIGN
	if (sensor == SENSOR_TS4631)
		return fpga_design >= BOARD_SLEEP_DESIGN;
#endif
	return false;
}

bool fpga_sleep(uint32_t time, uint32_t asleep)
{
	struct order *o = orders[0].busy ? &orders[1] : &orders[0];

	if (o->busy || !fpga_loaded)
		return false;

	o->to[0] = SLEEP;
	o->to[1] = 0;
	o->words[0] = (uint16_t)(time >> 8);
	o->words[1] = (uint16_t)(asleep >> 16);
	o->words[2] = (uint16_t)asleep;
	fpga_fix_order(o->words, 3);
	o->parts[0].data = o->to;
	o->parts[0].n = sizeof o->to;
	o->parts[1].data = o->words;
	o->parts[1].n = sizeof o->words;
	o->parts[2].data = 0;
	o->parts[2].n = 0;
	o->busy = true;

	if (!spi_queue(SPI_FPGA, 0, o->parts, sent, o)) {
		o->busy = false;
		return false;
	}

	return true;
}
