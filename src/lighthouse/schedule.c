/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 *	YusufOzmen01 <yusufmarquina@gmail.com>
 */

#include "schedule.h"
#include "schedule_tdm.h"
#include "debug.h"
#include "fpga.h"
#include "fpga_driver.h"
#include "fpga_sleep.h"
#include "fpga_time.h"
#include "imu.h"
#include "lep.h"
#include <string.h>
#include <compiler.h>
#include "schedule_types.h"

enum {
	MODE_OFF,
	MODE_ON,
	MODE_TEST /* no longer done */
};

static uint8_t mode, asked, sensor;

static bool capable;
static uint16_t margin; /* how long before a flash the sensors have to be woken */
static int64_t valid_from; /* nothing is scheduled before this time */

#define ORDERS 8

static struct item orders[ORDERS]; /* for the FPGA */
static uint8_t oldest, held;

static bool orders_put(const struct item *i, bool first)
{
	irqflags_t f = cpu_irq_save();
	bool room = held < ORDERS;

	if (room) {
		if (first)
			oldest = (oldest + ORDERS - 1) % ORDERS;

		orders[(oldest + (first ? 0 : held)) % ORDERS] = *i;
		held++;
	}

	cpu_irq_restore(f);
	return room;
}

static bool orders_take(struct item *i)
{
	irqflags_t f = cpu_irq_save();
	bool any = held;

	if (any) {
		*i = orders[oldest];
		oldest = (oldest + 1) % ORDERS;
		held--;
	}

	cpu_irq_restore(f);
	return any;
}

static void orders_clear(void)
{
	irqflags_t f = cpu_irq_save();
	held = 0;
	cpu_irq_restore(f);
}

static struct motion motion[10];
static uint32_t motion_at;

void schedule_motion(const void *sample)
{
	memcpy(&motion[motion_at], sample, sizeof motion[0]);
	motion_at = (motion_at + 1) % 10;
}

static bool accel_moving(uint32_t from, uint32_t samples)
{
	uint32_t g = 0x7FFFu / imu_accel_scale(), g2 = g * g, sum = 0;

	for (uint32_t i = from; i != motion_at; i = (i + 1) % 10) {
		uint32_t d =
			(uint32_t)(motion[i].accel[0] * motion[i].accel[0]) +
			(uint32_t)(motion[i].accel[1] * motion[i].accel[1]) +
			(uint32_t)(motion[i].accel[2] * motion[i].accel[2]) -
			g2;
		sum += d >> 31 ? 0u - d : d;
	}

	uint32_t trigger = (g2 * samples) << 3;
	if (sum < trigger)
		return false;

	debug_log("SS-Accel: sum=%d, trig=%d\n", (int)sum, (int)trigger);
	return true;
}

static bool gyro_moving(uint32_t from, uint32_t ms)
{
	uint32_t limit = (0xC7FE70u * ms) / imu_gyro_scale(), x = 0, y = 0,
		 z = 0;
	for (uint32_t i = from; i != motion_at; i = (i + 1) % 10) {
		x += (uint32_t)(motion[i].gyro[0] < 0 ? -motion[i].gyro[0] :
		                                        motion[i].gyro[0]);
		y += (uint32_t)(motion[i].gyro[1] < 0 ? -motion[i].gyro[1] :
		                                        motion[i].gyro[1]);
		z += (uint32_t)(motion[i].gyro[2] < 0 ? -motion[i].gyro[2] :
		                                        motion[i].gyro[2]);
	}

	if (x <= limit && y <= limit && z <= limit)
		return false;

	debug_log("SS-Gyro: x=%d, y=%d, z=%d, t=%d\n", (int)x, (int)y, (int)z,
	          (int)limit);
	return true;
}

bool schedule_moving(uint32_t ms)
{
	uint32_t rate = imu_rate(), samples = ms * rate / 1000;

	if (samples >= 10) {
		ms = 9000 / rate;
		samples = 9;
	}

	uint32_t from = (motion_at + 10 - samples) % 10;
	return accel_moving(from, samples) || gyro_moving(from, ms);
}

static struct {
	uint32_t awake[32], total, panics;
} stats;

static struct {
	int64_t time;
	uint32_t awake;
} stats_last;

static bool stats_first = true;

static void stats_reset(void)
{
	memset(&stats, 0, sizeof stats);
	stats_first = true;
}

static void stats_order(const struct order *o)
{
	if (stats_first) {
		stats_first = false;
		stats_last.time = o->time;
	} else {
		int64_t d = o->time - stats_last.time;
		if (d < 0) {
			debug_log("SS-stats: actions appeared out of order\n");
			return;
		}

		if ((uint64_t)d > 180 * FPGA_MS)
			stats_last.awake = 0xFFFFFFFF;

		uint32_t units = (uint32_t)(d >> 8);
		for (int i = 0; i < 32; i++)
			if (stats_last.awake >> i & 1)
				stats.awake[i] += units;

		stats.total += units;
		stats_last.time = o->time;
	}

	stats_last.awake = o->awake;
}

void schedule_print(void)
{
	uint64_t sum = 0;

	if (!stats.total) {
		debug_log("SS-stats: No data collected ");
		return;
	}

	debug_log("Total Scheduling Time: %u seconds\n",
	          (unsigned)(stats.total / (FPGA_SECOND / 256)));
	for (int i = 0; i < 32; i++) {
		debug_log(
			"Sensor %2d Awake: %u%%\n", i,
			(unsigned)((stats.awake[i] * 100 + 50) / stats.total));
		sum += stats.awake[i];
	}

	debug_log("Average Sensor Awake: %u%%\n",
	          (unsigned)(((sum * 100 + 50) >> 5) / stats.total));
	debug_log("TDM Scheduling Panics: %u\n", (unsigned)stats.panics);
}

/* 1.0 only, though SteamVR asks for it in 2.0 too */
static bool active(void)
{
	return mode == MODE_ON && !lep_sync_detecting() &&
	       fpga_can_sleep(sensor);
}

bool schedule_order(const struct order *o)
{
	if (valid_from >= o->time)
		return false;

	struct item i = { (uint16_t)((uint32_t)o->time >> 8), ~o->awake };
	if (!orders_put(&i, false))
		return false;

	stats_order(o);
	fpga_nudge();

	return true;
}

bool schedule_send(uint32_t most, bool forced)
{
	if (!forced && !active()) {
		orders_clear();
		return false;
	}

	for (uint32_t n = 0; n < most; n++) {
		struct item i;
		if (!orders_take(&i))
			return false;

		if (!fpga_sleep((uint32_t)i.time << 8, i.asleep)) {
			orders_put(&i, true);
			return true;
		}
	}

	return true;
}

bool schedule_waiting(void)
{
	return held;
}

void schedule_start_over_at(int64_t time)
{
	valid_from = time;
	if (fpga_now() < time)
		orders_clear();
}

void schedule_apply(uint32_t seconds, uint32_t awake)
{
	struct order o = { fpga_now() + FPGA_MS, awake, 0 };

	for (uint32_t n = 0; n < seconds * 10; n++) {
		if (held == ORDERS)
			schedule_send(8, true);

		o.time += 100 * FPGA_MS;
		schedule_order(&o);
	}

	o.time += 100 * FPGA_MS;
	o.awake = 0xFFFFFFFF;
	schedule_order(&o);
	schedule_send(8, true);
}

uint8_t schedule_mode(void)
{
	return asked;
}

void schedule_set(uint8_t wanted)
{
	asked = wanted;
	if (wanted == MODE_TEST)
		wanted = 0;
	if (capable) {
		if (!mode && wanted) {
			orders_clear();
			schedule_tdm_reset();
			stats_reset();
		}

		mode = wanted;
	} else
		mode = 0;

	if (mode == MODE_ON)
		debug_log("SS: sensor scheduling is enabled\n");
	else {
		if (mode) {
			debug_log(
				"SS: Unknown sensor scheduling mode.  Disabling scheduling\n");
			mode = 0;
		} else
			debug_log("SS: sensor scheduling is disabled\n");

		schedule_tdm_on(false);
		return;
	}

	schedule_tdm_on(true);
}

void schedule_start(uint8_t sensor_type, bool wanted)
{
	static const struct {
		uint8_t sleeps;
		uint16_t a, b;
	} types[12] = {
		{ 0, 0, 0 },       { 0, 0, 0 },       { 0, 0, 0 },
		{ 0, 0, 0 },       { 1, 2880, 2880 }, { 0, 0, 0 },
		{ 1, 2400, 2400 }, { 1, 2880, 2880 }, { 1, 528, 2928 },
		{ 1, 2400, 2400 }, { 1, 528, 2928 },  { 0, 0, 0 },
	};

	if (sensor_type >= 12)
		sensor_type = 0;

	sensor = sensor_type;
	capable = types[sensor_type].sleeps;
	if (capable)
		debug_log("SS: Sensor is capable of sleep\n");
	if (fpga_version() < FPGA_SLEEPS_FROM) {
		debug_log("SS: FPGA is not capable of sleep\n");
		capable = false;
	}

	margin = types[sensor_type].a > types[sensor_type].b ?
	                 types[sensor_type].a :
	                 types[sensor_type].b;
	schedule_set(wanted ? MODE_ON : MODE_OFF);
	valid_from = fpga_now() + 10 * FPGA_SECOND;
	schedule_tdm_reset();
	stats_reset();
	motion_at = 0;
	memset(motion, 0, sizeof motion);
}

uint16_t schedule_margin(void)
{
	return margin;
}

int64_t schedule_valid_from(void)
{
	return valid_from;
}

void schedule_count_panic(void)
{
	stats.panics++;
}
