/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "adc.h"
#include "board_def.h"
#include "debug.h"
#include "fault.h"
#include "pins.h"
#include "radio.h"
#include "radio_pins.h"
#include "stopwatch.h"
#include <string.h>
#include <pmc.h>

static struct {
	uint16_t channel;
	uint8_t irq, priority, enable_pin;
	uint32_t settle_us;
} list[] = {
	/* clang-format off */
	BOARD_ADC
	/* clang-format on */
	{ 0 },
};

#define N (sizeof list / sizeof *list - 1)

static struct {
	void (*f)(uint32_t);
	struct stopwatch *sw;
	bool settled, enabled;
} st[N]; /* sw runs since the reading was asked for */

/* to convert next, from bit 16 the radio chip's channels */
static volatile uint32_t wanted;
static volatile bool busy;

static void kick(void)
{
	while (!busy && (wanted & 0xFFFF)) {
		busy = true;
		ADC->ADC_CHER = wanted & 0xFFFF;
		wanted &= ~0xFFFFu;

		if (ADC->ADC_CHSR) {
			ADC->ADC_CR = ADC_CR_START;
			return;
		}

		busy = false;
	}
}

static void deliver(unsigned i, uint32_t v)
{
	void (*f)(uint32_t) = st[i].f;

	st[i].f = 0;
	if (f)
		f(v);
}

static void converted(void)
{
	uint32_t channels = ADC->ADC_CHSR & 0xFF;
	for (uint32_t ch = 0; channels; ch++, channels >>= 1) {
		if (!(channels & 1))
			continue;

		ADC->ADC_CHDR = 1u << ch;
		uint32_t v = ADC->ADC_CDR[ch];

		for (unsigned i = 0; i < N; i++) {
			if (list[i].channel != ch)
				continue;
			if (!st[i].settled) {
				if (stopwatch_us(st[i].sw) > list[i].settle_us)
					st[i].settled = true;

				wanted |= 1u << (list[i].channel & 0xFF);
				break;
			}

			uint8_t pin = list[i].enable_pin;
			if (pin != PIN_NONE) {
				bool shared = false;

				for (unsigned j = 0; j < N; j++)
					if (j != i &&
					    list[j].enable_pin == pin &&
					    st[j].f)
						shared = true;
				if (!shared) {
					pin_set_active(pin, false);
					st[i].enabled = false;
				}
			}

			deliver(i, v);
			break;
		}
	}

	if (ADC->ADC_CHSR == 0)
		busy = false;

	kick();
}

void ADC_Handler(void)
{
	if (ADC->ADC_ISR & 0xFF)
		converted();
}

bool adc_read(uint8_t i, void (*f)(uint32_t))
{
	if (i >= N || !f)
		return false;

	uint16_t ch = list[i].channel;
	if (ch < ADC_RADIO) {
		FAIL_IF(ch >= 8);
		if (st[i].f) {
			if (stopwatch_ms(st[i].sw) < 30)
				return false;

			debug_log("ADC: Read timeout (#%i)\n", i);
		}
	} else if (ch - ADC_RADIO >= 8)
		ASSERT_FAILED();

	wanted |= 1u << (ch & 0xFF);
	st[i].f = f;

	if (ch >= ADC_RADIO)
		return true;

	NVIC_ClearPendingIRQ(ADC_IRQn);
	NVIC_SetPriority(ADC_IRQn, list[i].priority);
	NVIC_EnableIRQ(ADC_IRQn);
	ADC->ADC_IER = 1u << list[i].irq;

	if (!st[i].enabled && list[i].enable_pin != PIN_NONE) {
		pin_set_active(list[i].enable_pin, true);
		st[i].enabled = true;
	}

	stopwatch_restart(st[i].sw);
	st[i].settled = !list[i].settle_us;

	return true;
}

void adc_supply(uint8_t i, uint8_t enable_pin, uint32_t settle_us)
{
	if (i >= N)
		return;

	list[i].enable_pin = enable_pin;
	list[i].settle_us = settle_us;
}

void adc_stopwatches(void)
{
	FAIL_IF(N > 5);
	memset(st, 0, sizeof st);

	for (unsigned i = 0; i < N; i++) {
		if (list[i].channel >= ADC_RADIO)
			continue;
		if (st[i].sw)
			stopwatch_restart(st[i].sw);
		else
			st[i].sw = stopwatch_new();

		FAIL_IF(!st[i].sw);
		st[i].enabled = false;
	}
}

void adc_radio_channels(void)
{
	for (unsigned i = 0; i < N; i++)
		if (list[i].channel >= ADC_RADIO)
			radio_analog_channel(list[i].channel,
			                     list[i].enable_pin,
			                     list[i].settle_us);
}

void adc_radio_value(uint16_t channel, uint32_t v)
{
	for (unsigned i = 0; i < N; i++)
		if (list[i].channel == channel && st[i].f) {
			deliver(i, v);
			return;
		}
}

void adc_poll(void)
{
	__disable_irq();
	kick();
	uint32_t radio = wanted >> 16;
	wanted &= 0xFFFF;
	__enable_irq();

	if (radio)
		radio_analog(radio);
}

void adc_init_hw(void)
{
	ADC->ADC_CR = ADC_CR_SWRST;
	ADC->ADC_MR = 0x22040800;
	ADC->ADC_EMR = 0;
	ADC->ADC_EMR &= ~(7u << 16);
	ADC->ADC_MR &= ~0x8Fu;
	ADC->ADC_EMR |= 1u << 20;
	ADC->ADC_CHDR = 0xFFFFFFFF;
	pmc_enable_periph_clk(ID_ADC);
	adc_stopwatches();
}
