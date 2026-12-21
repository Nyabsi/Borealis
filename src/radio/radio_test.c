/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "radio_test.h"
#include "debug.h"
#include "nrf52.h"
#include "radio.h"

static bool testing;
static void (*test_result)(uint8_t what, const uint8_t *data);

static void test_mode(void)
{
	if (nrf52_send(NRF_TEST_MODE, "TEST", 4))
		testing = true;
}

bool radio_test(uint8_t what, const uint8_t *data, uint32_t n,
                void (*result)(uint8_t, const uint8_t *))
{
	test_result = result;
	test_mode();

	if (what == NRF_DTM_COMMAND)
		debug_log(
			"Wireless DTM Command.... Cmd: 0x%x, Freq: 0x%x, Len: 0x%x, Payload: 0x%x\n",
			data[0], data[1], data[2], data[3]);
	return nrf52_send(what, data, n);
}

bool radio_test_start(void (*result)(uint8_t, const uint8_t *))
{
	test_result = result;
	testing = nrf52_send(NRF_DTM_START, 0, 0);
	return testing;
}

void radio_test_stop(void)
{
	if (nrf52_send(NRF_TEST_STOP, 0, 0))
		testing = true;
}

void radio_test_ready(void)
{
	testing = true;
}

void radio_test_reset(void)
{
	radio_reset();
	testing = false;
}

void radio_test_result(uint8_t what, const uint8_t *data)
{
	if (test_result)
		test_result(what, data);
}
