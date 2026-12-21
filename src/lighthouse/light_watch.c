/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "light_watch.h"
#include "common.h"
#include "debug.h"
#include "fpga.h"
#include "fpga_driver.h"
#include "lep.h"
#include "sob.h"
#include "FreeRTOS.h"
#include "task.h"

/* in ms, how long each kind of silence may last and how soon after a try the next */
#define NO_LIGHT 1000
#define NO_STATION 3000
#define NOT_SENT 1000
#define AGAIN 3000
/* in ms, how often the FPGA is asked for its version, and how many wrong answers in a row are too many */
#define ASK 1000
#define SILENT 3

static uint32_t light, known, sent, tried, restarts, resets, stuck, asked;
static uint8_t silent;
static bool told;

void light_watch_seen(bool is_known)
{
	light = xTaskGetTickCount();
	if (is_known)
		known = light;
}

void light_watch_sent(void)
{
	sent = xTaskGetTickCount();
	told = false;
}

void light_watch_step(void)
{
	uint32_t now = xTaskGetTickCount();

	/* an FPGA that stopped answering only works again once loaded anew */
	if (now - asked >= ASK) {
		asked = now;
		silent = fpga_answers() ? 0 : silent + 1;
		FAIL_IF(silent >= SILENT);
	}

	if (!lep_sync_detecting() || fpga_suspended()) {
		light = known = sent = now;
		return;
	}

	if (now - tried < AGAIN)
		return;
	if (now - light >= NO_LIGHT) {
		tried = now;
		restarts++;
		debug_log("Light: none for %u ms, the sensors start again\n",
		          (unsigned)(now - light));
		fpga_restart_sensors();
	} else if (now - known >= NO_STATION) {
		tried = known = now;
		resets++;
		debug_log("Light: no station known for %u ms, looking afresh\n",
		          (unsigned)NO_STATION);
		sob_reset();
	} else if (now - known < NOT_SENT && now - sent >= NOT_SENT && !told) {
		told = true;
		stuck++;
		debug_log(
			"Light: stations known but no report taken for %u ms\n",
			(unsigned)(now - sent));
	}
}

void light_watch_print(void)
{
	debug_log(
		"Light: sensors started again %u times, stations looked for afresh %u times, reports not taken %u times\n",
		(unsigned)restarts, (unsigned)resets, (unsigned)stuck);
}
