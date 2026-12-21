/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "alarm.h"
#include <pmc.h>
#include <tc.h>

static TcChannel *const timer = &TC0->TC_CHANNEL[2];
static void (*ring)(void);

void alarm_start(void (*f)(void))
{
	ring = f;
	pmc_enable_periph_clk(ID_TC2);
	timer->TC_CCR = TC_CCR_CLKDIS;
	timer->TC_CMR = TC_CMR_TCCLKS_TIMER_CLOCK3 | TC_CMR_WAVE |
	                TC_CMR_WAVSEL_UP_RC | TC_CMR_CPCSTOP;
	(void)timer->TC_SR;
	timer->TC_IER = TC_IER_CPCS;
	NVIC_SetPriority(TC2_IRQn, 5);
	NVIC_ClearPendingIRQ(TC2_IRQn);
	NVIC_EnableIRQ(TC2_IRQn);
}

void alarm_set(uint32_t us)
{
	/* it counts 15 for every 4 us, up to 17 ms */
	if (us < 5)
		us = 5;
	if (us > 17000)
		us = 17000;

	timer->TC_RC = us * 15 / 4;
	timer->TC_CCR = TC_CCR_CLKEN | TC_CCR_SWTRG;
}

void alarm_stop(void)
{
	NVIC_DisableIRQ(TC2_IRQn);
	timer->TC_CCR = TC_CCR_CLKDIS;
	timer->TC_IDR = TC_IDR_CPCS;
	pmc_disable_periph_clk(ID_TC2);
	ring = 0;
}

bool alarm_interrupt(void)
{
	if (!ring)
		return false;

	(void)timer->TC_SR;
	ring();

	return true;
}
