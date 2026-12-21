/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

/*
 * Haptics as a level on a pin, for a board that has no motor of its own and
 * passes the pulse on to whatever is plugged into it. Timed by the tick, so
 * to the millisecond.
 */

#include "haptics_gpio.h"
#include "battery.h"
#include "battery_ti.h"
#include "config.h"
#include "inputs.h"
#include "pins.h"
#include "ticks.h"

static struct {
	uint8_t enable, signal; /* pins */
	bool ready;
	uint16_t multiplier;
	uint16_t on_ms, off_ms;
	volatile uint32_t pulses; /* still to do */
	uint16_t priority;
	uint32_t longest_us;
} h;

static int setup(void)
{
	if (h.ready)
		return 0;

	uint16_t least_ma = (uint16_t)config_int("min_haptics_current_ma", 900);
	if (usb_power() && battery_ti_on() &&
	    battery_ti_available_ma() < least_ma)
		return 1;

	h.enable = (uint8_t)board_place(F_HAPTICS);
	h.signal = (uint8_t)board_place(F_HAPTICS_SIGNAL);
	if (h.enable == 0xFF || h.signal == 0xFF)
		return 1;

	uint32_t m = config_int("haptic_pulse_width_multiplier", 1);
	h.multiplier = m >= 1000 ? 1000 : m > 1 ? (uint16_t)m : 1;
	h.longest_us = config_int("haptics_max_pulse_length_usec", 3999);
	pin_set_active(h.enable, true);
	h.ready = true;

	return 0;
}

static void pulse_end(uint32_t arg);

static void pulse_begin(uint32_t arg)
{
	(void)arg;
	pin_set_active(h.signal, true);
	tick_after(pulse_end, h.on_ms, true, 0);
}

static void pulse_end(uint32_t arg)
{
	(void)arg;
	pin_set_active(h.signal, false);
	h.pulses = h.pulses - 1;
	if (h.pulses)
		tick_after(pulse_begin, h.off_ms, true, 0);
	else
		h.priority = 0;
}

int haptics_gpio_pulse(uint32_t us, uint32_t count, uint32_t between_us,
                       uint16_t priority)
{
	if (!h.ready && setup())
		return 1;
	if (h.pulses && h.priority > priority)
		return 1;
	if (!count || !us)
		return 0;

	tick_cancel(pulse_begin, 0);
	tick_cancel(pulse_end, 0);

	if (h.multiplier != 1) {
		count = 1;
		between_us *= h.multiplier;
		us *= h.multiplier;
	}

	if (us > h.longest_us)
		us = h.longest_us;

	h.on_ms = us < 1000 ? 1 : (uint16_t)(us / 1000);
	h.off_ms = (uint16_t)(between_us / 1000);
	h.pulses = count;
	h.priority = priority;
	pulse_begin(0);

	return 0;
}

bool haptics_gpio_idle(void)
{
	return h.pulses == 0;
}

int haptics_gpio_shutdown(void)
{
	if (!h.ready)
		return 1;

	tick_cancel(pulse_begin, 0);
	tick_cancel(pulse_end, 0);
	h.pulses = 0;
	h.priority = 0;
	pin_set_active(h.signal, false);
	pin_set_active(h.enable, false);
	h.ready = false;

	return 0;
}
