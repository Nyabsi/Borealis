/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 *	YusufOzmen01 <yusufmarquina@gmail.com>
 */

#include "schedule_tdm.h"
#include "schedule.h"
#include "debug.h"
#include "fpga_time.h"
#include "schedule_tdm_types.h"

#define ROUND (FPGA_SECOND / 30) /* four turns */
#define BASE_TURN (FPGA_SECOND / 120)
#define SYNC_WINDOW 0x11170

static struct {
	bool stalled, was_stalled, on;
	uint32_t rounds;
	int64_t latest;
} tdm;

static struct {
	uint32_t oldest, next, newest, kept, unused, to_do;
	struct cluster round[20];
} past;

static struct cluster now;

static void cluster_start(struct cluster *c, int64_t time)
{
	c->awake = 0;
	c->first = c->flash[0] = time;
	c->flash[1] = c->flash[2] = c->flash[3] = 0;
	c->full = 0;
}

static void cluster_add(struct cluster *c, int64_t time)
{
	for (int i = 0; i < 4; i++) {
		uint32_t d = (uint32_t)c->flash[i] - (uint32_t)time;
		if (d >> 31)
			d = 0u - d;
		if (d > 1000)
			continue;
		if (time < c->flash[i])
			c->flash[i] = time;
		return;
	}

	for (int i = 0; i < 4; i++)
		if (!c->flash[i]) {
			c->flash[i] = time;
			return;
		}
}

void schedule_tdm_reset(void)
{
	tdm.latest = INT64_MIN;
	past.oldest = past.next = past.kept = past.to_do = 0;
	past.newest = 19;

	for (int i = 0; i < 20; i++)
		cluster_start(&past.round[i], 0);

	cluster_start(&now, 0);
}

static const struct cluster *round_before(uint32_t time, uint32_t ago,
                                          int32_t slack)
{
	uint32_t i = past.oldest;
	for (uint32_t n = 0; n < past.kept; n++, i = (i + 1) % 20) {
		uint32_t u = time - (uint32_t)past.round[i].first - ago;
		if (u >> 31)
			u = 0u - u;
		if ((int32_t)u < slack)
			return &past.round[i];

		u -= 20000;
		if (u >> 31)
			u = 0u - u;
		if ((int32_t)u < slack + 1000)
			return &past.round[i];
	}

	return 0;
}

static void round_keep(const struct cluster *c, bool start_again)
{
	if (start_again)
		tdm.rounds = 0;
	if (past.kept >= 20)
		past.oldest = (past.oldest + 1) % 20;
	else
		past.kept++;
	if (past.to_do >= 20)
		past.next = (past.next + 1) % 20;
	else
		past.to_do++;

	past.newest = (past.newest + 1) % 20;
	past.round[past.newest] = *c;

	if (tdm.rounds % 20 < 4)
		past.round[past.newest].awake = 0xFFFFFFFF;

	tdm.rounds++;
}

static uint32_t stations(const struct cluster *c)
{
	uint32_t n = 0;

	for (int i = 0; i < 4; i++)
		n += c->flash[i] && c->flash[i] - c->first <= SYNC_WINDOW;

	return n;
}

static uint32_t station_count(void)
{
	uint32_t rounds[5] = { 0 }, i = past.oldest;

	for (uint32_t n = 0; n < past.kept; n++, i = (i + 1) % 20)
		rounds[stations(&past.round[i])]++;

	if (rounds[4] >= 3)
		return 4;

	return rounds[3] + rounds[4] >= 3 ? 3 : 2;
}

static uint32_t awake_after(uint32_t i, uint32_t count)
{
	const struct cluster *c = &past.round[i];

	if (count < 3)
		return c->awake;

	/* that sweep's last turn */
	uint32_t back = 2 * count - 4;
	const struct cluster *same = &past.round[(i + 20 - back) % 20];
	uint32_t apart = (uint32_t)c->first - (uint32_t)same->first;

	if (apart - back * BASE_TURN + 1000 < 2000)
		return same->awake;

	return 0xFFFFFFFF;
}

static void plan(void)
{
	uint32_t taken = 0, count = station_count();

	while (past.to_do) {
		const struct cluster *c = &past.round[past.next];
		int64_t next = c->first + ROUND;
		struct order o = { next - schedule_margin() - 21000, 0xFFFFFFFF,
		                   0 };
		uint32_t n = 0;

		if (schedule_order(&o))
			n++;

		o = (struct order){ next + 0x6B6C,
		                    awake_after(past.next, count), 0 };
		if (schedule_order(&o))
			n++;

		past.next = (past.next + 1) % 20;
		taken += n;
		past.to_do--;
	}

	if (!schedule_send(taken, false))
		tdm.stalled = fpga_now() < schedule_valid_from();
	if (!tdm.was_stalled && tdm.stalled)
		debug_log("SS-TDM: TDM schedule is stalled\n");
	else if (tdm.was_stalled && !tdm.stalled)
		debug_log("SS-TDM: TDM schedule has resumed\n");

	tdm.was_stalled = tdm.stalled;
}

static void panic(const struct cluster *c)
{
	debug_log("SS-TDM: Panic!\n");
	schedule_count_panic();
	uint32_t i = past.oldest;
	for (uint32_t n = 0; n < past.kept; n++, i = (i + 1) % 20)
		debug_log("SS-TDM: time diff: %9u\tmask: %08x\n",
		          (unsigned)((uint32_t)c->first -
		                     (uint32_t)past.round[i].first),
		          (unsigned)past.round[i].awake);

	debug_log("SS-TDM: reference time: %08x\tmask: %08x\n",
	          (unsigned)c->first, (unsigned)c->awake);
}

void schedule_pulse(int64_t time, uint32_t width, uint8_t sensor)
{
	uint32_t bit = 1u << sensor;

	if (!tdm.on)
		return;
	if (tdm.latest < time)
		tdm.latest = time;
	if (width - 0xA8D >= 0x1003) {
		now.awake |= bit;
		return;
	}

	if (!now.first) {
		cluster_start(&now, time);
		return;
	}

	if (now.first + 0x549BB < time) { /* this flash begins a new round */
		bool same_base =
			     round_before((uint32_t)now.first, BASE_TURN, 1000),
		     round = round_before((uint32_t)now.first, ROUND, 200);
		uint32_t kept = past.kept;
		bool moved = schedule_moving(9);

		if (!kept)
			moved = true;
		if (!kept || (kept >= 4 ? same_base && round : same_base)) {
			round_keep(&now, moved);
			plan();
			cluster_start(&now, time);
			return;
		}

		panic(&now);
		schedule_start_over_at(time + FPGA_SECOND);
		schedule_tdm_reset();
		return;
	}

	if (time < now.first)
		now.first = time;

	cluster_add(&now, time);
	if (now.full) { /* never set */
		debug_log("SS-TDM: window start time: %9u\n",
		          (unsigned)now.first);
		for (int i = 0; i < 4; i++)
			debug_log("SS-TDM: cluster: %9u\ttime diff: %9d\n",
			          i + 1,
			          (int)((uint32_t)now.flash[i] -
			                (uint32_t)now.first));

		debug_log("SS-TDM: time: %9u, width: %5d\n", (unsigned)time,
		          (int)width);
		schedule_start_over_at(time + FPGA_SECOND);
	}

	if (now.first + SYNC_WINDOW < time)
		now.awake |= bit;
}

void schedule_tdm_on(bool on)
{
	if (!on) {
		tdm.on = false;
		debug_log("SS-TDM: TDM scheduling disabled\n");
		return;
	}

	if (!tdm.on)
		schedule_tdm_reset();

	tdm.on = true;
	debug_log("SS-TDM: TDM scheduling enabled\n");
}
