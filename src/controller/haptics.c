/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "haptics.h"
#include "haptics_gpio.h"
#include "haptics_timer.h"
#include "board_def.h"
#include "config.h"
#include "debug.h"
#include "mapped.h"
#include <string.h>

static bool enabled, started; /* started after the power-on song */
static bool by_mapped;        /* the driver is "mapped_input", not "timer" */
#ifdef BOARD_HAPTICS_GPIO
static bool by_gpio; /* the driver is "gpio" */
#else
#define by_gpio false
#endif

void haptics_start(void)
{
	enabled = config_int("haptics", 0) != 0;
	if (!enabled)
		return;

	const char *name = config_text("haptics_driver");
	if (!strcmp(name, "timer"))
		debug_log("Haptics driver: %s\n", name);
	else if (!strcmp(name, "mapped_input")) {
		debug_log("Haptics driver: %s\n", name);
		by_mapped = true;
	}
#ifdef BOARD_HAPTICS_GPIO
	else if (!strcmp(name, "gpio")) {
		debug_log("Haptics driver: %s\n", name);
		by_gpio = true;
	}
#endif
	else
		debug_log("Haptics driver default selected: %s\n", "timer");
}

void haptics_song(uint8_t which)
{
	if (!enabled)
		return;
	if (by_mapped)
		mapped_song(which);
	else if (by_gpio)
		; /* a level on a pin plays no songs */
	else if (haptics_timer_song(which))
		return;
	if (which == SONG_ON)
		started = true;
}

bool haptics_started(void)
{
	return started;
}

int haptics_pulse(uint32_t us, uint32_t count, uint32_t between_us,
                  uint16_t priority)
{
	if (!enabled)
		return 1;
	if (by_gpio)
		return haptics_gpio_pulse(us, count, between_us, priority);
	if (!by_mapped)
		return haptics_timer_pulse(us, count, between_us, priority);

	mapped_pulse(us, count, between_us, priority);
	return 0;
}

bool haptics_idle(void)
{
	if (!enabled || by_mapped)
		return true; /* the second processor plays on its own */
	if (by_gpio)
		return haptics_gpio_idle();
	return haptics_timer_idle();
}

int haptics_shutdown(void)
{
	if (!enabled)
		return 1;
	if (by_mapped)
		return 0;
	if (by_gpio)
		return haptics_gpio_shutdown();
	return haptics_timer_shutdown();
}
