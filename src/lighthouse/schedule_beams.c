/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "schedule_beams.h"
#include "alarm.h"
#include "board_def.h"
#include "config.h"
#include "debug.h"
#include "fpga.h"
#include "fpga_clock.h"
#include "fpga_sleep.h"
#include "fpga_time.h"
#include "imu.h"
#include "lep.h"
#include "light_watch.h"
#include "schedule.h"
#include "sob.h"
#include "sweeps.h"
#include "identity.h"
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"

#define US FPGA_US
#define MS (1000 * US)
#define TURN (20 * MS)
/* orders are sent this long before their time */
#define AHEAD (500 * US)
#define WAKING (50 * US)
#define LEAD (WAKING + 100 * US)
#define HANDOVER (2 * WAKING)
#define SPACING (500 * US)
/* the FPGA wakes every sensor 5.4 ms after the last order it got */
#define RENEW (4 * MS)

#ifdef BOARD_BEAMS
static const struct beams sets[] = { BOARD_BEAMS };
#else
static const struct beams sets[1];
#endif
#ifndef BOARD_BEAMS_SET
#define BOARD_BEAMS_SET 0
#endif
static const struct beams *board = sets;
static uint8_t still_groups, sensor;

/* 2 schedules but leaves the sensors awake */
static volatile uint8_t mode, asked;
static bool running; /* the alarm is in use */
static volatile bool ready, still, everyone;
static uint8_t why;
static uint32_t everyone_until, asleep, ordered;
static uint32_t strays, looked_at, hungry_at;
static bool hungry;

static struct {
	uint32_t time, asleep;
} past[64];

static uint32_t newest;

static struct {
	uint64_t passed, slept, together[3];
	uint32_t last, orders, refused, seen, missed, surprises;
} stats;

static uint32_t lookout(uint32_t slot)
{
	if (!still || !still_groups)
		return board->lookouts[slot % 4];

	uint32_t pair = board->still[slot % still_groups];
	uint32_t low = pair & -pair;
	return slot / still_groups % 2 ? pair & ~low : low;
}

static void sooner(uint32_t now, uint32_t *next, uint32_t t)
{
	if (t - now < *next - now)
		*next = t;
}

static bool apply(uint32_t now, uint32_t want)
{
	uint32_t passed = now - stats.last;

	if (passed < 100 * MS) {
		if (everyone && why < 3)
			stats.together[why] += passed;

		stats.passed += passed;
		stats.slept +=
			(uint64_t)passed * (uint32_t)__builtin_popcount(asleep);
	}

	stats.last = now;
	if (want == asleep && (!want || now - ordered < RENEW))
		return true;
	if (mode != BEAMS_TEST && !fpga_sleep(now, want)) {
		stats.refused++;
		return false;
	}

	asleep = want;
	ordered = now;
	stats.orders++;
	newest = (newest + 1) % 64;
	past[newest].time = now;
	past[newest].asleep = want;

	return true;
}

static void act(void)
{
	uint32_t now = fpga_clock_now() + AHEAD, next = now + RENEW, want = 0;

	if (!ready || !fpga_clock_good())
		everyone = false;
	else if (everyone && (int32_t)(everyone_until - now) > 0)
		sooner(now, &next, everyone_until);
	else {
		everyone = false;
		if (!sweeps_due(now, LEAD, &next)) {
			uint32_t slot = now / TURN, watch = lookout(slot);

			want = board->sensors & ~watch;
			sooner(now, &next, (slot + 1) * TURN);

			if (asleep & watch) {
				want &= asleep;
				sooner(now, &next, now + HANDOVER);
			} else if (asleep && next - now < SPACING)
				want &= asleep;
		}
	}

	if (!apply(now, want))
		next = now + 50 * US;

	alarm_set((next - now) / US + 1);
}

static void wake_everyone(uint32_t ticks, uint8_t cause)
{
	why = cause;
	uint32_t until = fpga_clock_now() + ticks;

	if (everyone && (int32_t)(until - everyone_until) < 0)
		return;

	everyone_until = until;
	if (!everyone)
		alarm_set(0);

	everyone = true;
}

static void look_around(void)
{
	uint32_t t = xTaskGetTickCount();

	if (!sob_hungry())
		hungry = false;
	else if (!hungry || t - hungry_at > 10000) {
		hungry = true;
		hungry_at = t;
	}

	if (hungry && t - hungry_at < 2000)
		wake_everyone(10 * MS, 2);
	else if (strays && t - looked_at > (still ? 10000u : 1000u)) {
		looked_at = t;
		wake_everyone(100 * MS, 1);
	}

	strays = 0;
}

static void stop(void)
{
	taskENTER_CRITICAL();
	ready = false;

	if (asleep)
		alarm_set(0);
	else {
		alarm_stop();
		running = false;
		sweeps_clear();
	}

	taskEXIT_CRITICAL();
}

void schedule_beams_step(void)
{
	if (mode != asked) {
		if (running) {
			stop();
			return;
		}

		memset(&stats, 0, sizeof stats);
		mode = asked;
	}

	if (mode == BEAMS_OFF)
		return;

	bool can = (mode == BEAMS_TEST || fpga_can_sleep(sensor)) &&
	           lep_sync_detecting() && !fpga_suspended() &&
	           !imu_suspended() && !schedule_mode() && sob_steady();
	taskENTER_CRITICAL();

	if (!running) {
		running = true;
		sweeps_clear();
		alarm_start(act);
		alarm_set(0);
	}

	still = imu_still();
	sweeps_still(still);
	sweeps_drop(fpga_clock_now(), still ? 500 : 3);

	if (ready && !can)
		sweeps_clear();
	if (ready != can || fpga_clock_now() + AHEAD - stats.last > 50 * MS) {
		ready = can;
		alarm_set(0);
	}

	if (ready)
		look_around();

	taskEXIT_CRITICAL();
}

static bool slept(uint32_t time, uint8_t sensor)
{
	for (uint32_t n = 0; n < 63; n++) {
		uint32_t i = (newest + 64 - n) % 64, before = (i + 63) % 64;
		if ((int32_t)(time - past[i].time) < 0)
			continue;

		uint32_t off = past[i].asleep;
		if (time - past[i].time < WAKING)
			off |= past[before].asleep;
		return off >> sensor & 1;
	}

	return false;
}

void schedule_beams_flash(uint8_t base, uint8_t sensor, int64_t time,
                          uint32_t period)
{
	if (mode == BEAMS_OFF)
		return;

	taskENTER_CRITICAL();
	stats.seen++;

	if (mode == BEAMS_TEST && ready && slept((uint32_t)time, sensor))
		stats.missed++;
	else if (!sweeps_seen(base, (uint32_t)time, period) && ready) {
		stats.surprises++;
		/* a surprise from a station already followed gets a window of its own next turn */
		if (sweeps_of(base) < 2)
			wake_everyone(TURN, 0);
	}

	taskEXIT_CRITICAL();
}

void schedule_beams_stray(void)
{
	strays++;
}

void schedule_beams_forget(uint8_t base)
{
	if (mode == BEAMS_OFF)
		return;

	taskENTER_CRITICAL();
	sweeps_forget(base);
	taskEXIT_CRITICAL();
}

void schedule_beams_set(uint8_t wanted)
{
	asked = wanted > BEAMS_TEST || !board->sensors ? BEAMS_OFF : wanted;
}

void schedule_beams_start(uint8_t sensor_type)
{
	board = &sets[BOARD_BEAMS_SET];
	for (still_groups = 0; still_groups < 12 && board->still[still_groups];)
		still_groups++;

	sensor = sensor_type;
	schedule_beams_set((uint8_t)config_int("beam_scheduling", BEAMS_OFF));
}

void schedule_beams_print(void)
{
	static const char *const names[] = { "off", "on", "test" };
	uint32_t count = (uint32_t)__builtin_popcount(board->sensors),
		 awake = 10 * count;

	if (stats.passed)
		awake -= (uint32_t)(stats.slept * 10 / stats.passed);

	debug_log("SS-beams: %s, %s, %s, clock %s\n", names[mode],
	          ready ? "running" : "waiting", still ? "still" : "moving",
	          fpga_clock_good() ? "good" : "not known");
	if (!fpga_can_sleep(sensor))
		debug_log(
			"SS-beams: the FPGA's design cannot put sensors to sleep\n");

	debug_log("SS-beams: %u sweeps followed, %u.%u of %d sensors awake\n",
	          (unsigned)sweeps_count(), (unsigned)(awake / 10),
	          (unsigned)(awake % 10), (int)count);
	debug_log("SS-beams: %u orders, %u refused, %u surprises\n",
	          (unsigned)stats.orders, (unsigned)stats.refused,
	          (unsigned)stats.surprises);
	debug_log(
		"SS-beams: all awake for surprises %u ms, unknown flashes %u ms, lost stations %u ms\n",
		(unsigned)(stats.together[0] / MS),
		(unsigned)(stats.together[1] / MS),
		(unsigned)(stats.together[2] / MS));
	light_watch_print();
	debug_log("SS-beams: %u flashes, %u would be missed\n",
	          (unsigned)stats.seen, (unsigned)stats.missed);
}
