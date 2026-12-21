/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "radio_update.h"
#include "debug.h"
#include "nrf52.h"
#include "radio.h"
#include "vrc.h"

static uint16_t update_steps; /* steps the radio answered */
static bool update_error;     /* one of them failed */
volatile bool radio_poked;    /* the radio's pin said it has something */

bool radio_update_begin(void)
{
	if (!radio_enabled())
		return false;

	update_steps = 0;
	update_error = false;
	radio_set_waiting();

	return nrf52_send(NRF_UPDATE_START, 0, 0);
}

bool radio_update_data(const uint8_t *d, uint32_t n)
{
	if (!radio_enabled())
		return false;

	radio_set_waiting();
	return nrf52_send(NRF_UPDATE_DATA, d, n);
}

bool radio_update_end(const void *digest, bool test)
{
	if (!radio_enabled())
		return false;

	radio_set_waiting();
	if (!test)
		return nrf52_send(NRF_UPDATE_END, digest, 16);

	nrf52_send(NRF_UPDATE_END_TEST, digest, 16);
	return true;
}

uint32_t radio_update_status(void)
{
	return update_steps | (uint32_t)update_error << 16;
}

void radio_update_answered(uint8_t what, uint16_t status)
{
	vrc_update_answer(status);
	update_error = update_error || status;
	update_steps++;

	if (what == NRF_UPDATE_END || what == NRF_UPDATE_END_TEST) {
		debug_log("RF update: %d %s\n", status,
		          status ? "FAIL" : "PASS");
		radio_reset();
	}
}
