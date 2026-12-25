/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "pairing.h"
#include "battery.h"
#include "buttons.h"
#include "config.h"
#include "inputs.h"
#include "pins.h"
#include "ticks.h"
#include "watchman.h"

static uint8_t b_pair, b_pair2;
static uint32_t pair_ms;
static bool held;

static bool down(uint8_t button)
{
	uint8_t pin = button_pin(button);

	return button != BUTTON_NONE && pin_ready(pin) && pin_is_active(pin);
}

static bool both_held(bool starting)
{
	bool first = false, second = false;

	if (starting) {
		uint8_t line = (uint8_t)board_place(F_SYSTEM_BUTTON),
			pin = button_pin(b_pair), pin2 = button_pin(b_pair2);

		if (!usb_power() && line != 0xFF && pin2 != pin) {
			first = pin == line;
			second = pin2 == line;
		}

		first = first || down(b_pair);
		second = second || down(b_pair2);
	}

	return (button_pressed(b_pair) || first) &&
	       (b_pair2 == BUTTON_NONE || button_pressed(b_pair2) || second);
}

static void pairing_button(uint8_t button, uint8_t edge)
{
	(void)button;

	if (held) {
		if (edge == EDGE_RELEASE) {
			held = false;
			tick_cancel(watchman_ask_to_pair, 0);
		}
	} else if (both_held(false)) {
		held = true;
		tick_after(watchman_ask_to_pair, pair_ms, true, 0);
	}
}

static void check_at_start(uint32_t arg)
{
	(void)arg;

	if (!pin_ready(button_pin(b_pair)) || !pin_ready(button_pin(b_pair2)))
		return;

	tick_cancel(check_at_start, 0);
	if (!both_held(true))
		return;

	held = true;
	tick_after(watchman_ask_to_pair, 500, true, 0);
}

void pairing_start(void)
{
	pair_ms = config_int("pairing_button_press_ms", 2000);
	b_pair = button_for(BUTTON_PAIR);
	b_pair2 = button_for(BUTTON_PAIR_WITH);
	button_listen(pairing_button, b_pair, EDGE_PRESS | EDGE_RELEASE);
	button_listen(pairing_button, b_pair2, EDGE_PRESS | EDGE_RELEASE);

	if (b_pair2 != BUTTON_NONE)
		tick_after(check_at_start, 10, false, 0);
}
