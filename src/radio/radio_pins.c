/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "radio_pins.h"
#include "adc.h"
#include "nrf52.h"
#include "pins.h"
#include <string.h>

static bool has_pins;

static void send(const void *m, uint32_t n)
{
	for (int k = 0; k < 3; k++)
		if (nrf52_send(NRF_PINS, m, n))
			return;
}

static void own_pins(void)
{
	static const uint8_t analog[7] = { RP_ANALOG_START, 0, 0, 0, 0, 2, 0 };

	pins_radio_setup(true);

	send(analog, sizeof analog);

	adc_radio_channels();
}

void radio_analog(uint32_t channels)
{
	uint8_t m[9] = { RP_ANALOG_READ, 0, 0, 0, 0 };

	memcpy(m + 5, &channels, 4);

	if (has_pins)
		send(m, sizeof m);
}

void radio_analog_channel(uint16_t channel, uint8_t pin, uint32_t settle_us)
{
	uint8_t m[19] = { RP_ANALOG_CHANNEL,
	                  0,
	                  0,
	                  0,
	                  0,
	                  (uint8_t)(channel - ADC_RADIO),
	                  9,
	                  0,
	                  0,
	                  2,
	                  1,
	                  3 };

	if (pin != PIN_NONE) {
		bool high = pin_active_high(pin);

		m[12] = (uint8_t)(pin_hw(pin) - HW_RADIO);
		m[13] = high;
		memcpy(m + 14, &settle_us, 4);
		m[18] = 1;
	}

	if (has_pins)
		send(m, sizeof m);
}

void radio_pin(uint8_t what, uint8_t n, uint8_t value)
{
	uint8_t m[7] = { what, 0, 0, 0, 0, n, value };

	if (has_pins)
		send(m, sizeof m);
}

void radio_pin_sense(uint8_t n, uint8_t sense, bool on)
{
	uint8_t m[9] = { RP_SENSE, 0, 0, 0, 0, n, sense, on, 0 };

	if (has_pins)
		send(m, sizeof m);
}

void radio_pins_offered(uint8_t v)
{
	has_pins = v == 1;
	if (v == 1)
		own_pins();
}

void radio_pins_unknown(void)
{
	has_pins = false;
	pins_radio_setup(false);
}
