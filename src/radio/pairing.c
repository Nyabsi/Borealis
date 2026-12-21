/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "pairing.h"
#include "buttons.h"
#include "config.h"
#include "ticks.h"
#include "watchman.h"

static uint8_t b_pair, b_pair2;
static uint32_t pair_ms;

static void pairing_button(uint8_t button, uint8_t edge)
{
	static bool held;

	(void)button;

	if (held) {
		if (edge == EDGE_RELEASE) {
			held = false;
			tick_cancel(watchman_ask_to_pair, 0);
		}
	} else if (button_pressed(b_pair) &&
	           (b_pair2 == BUTTON_NONE || button_pressed(b_pair2))) {
		held = true;
		tick_after(watchman_ask_to_pair, pair_ms, true, 0);
	}
}

void pairing_start(void)
{
	pair_ms = config_int("pairing_button_press_ms", 2000);
	b_pair = button_for(BUTTON_PAIR);
	b_pair2 = button_for(BUTTON_PAIR_WITH);
	button_listen(pairing_button, b_pair, EDGE_PRESS | EDGE_RELEASE);
	button_listen(pairing_button, b_pair2, EDGE_PRESS | EDGE_RELEASE);
}
