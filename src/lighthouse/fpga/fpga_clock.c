/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "fpga_clock.h"
#include "FreeRTOS.h"
#include "task.h"

#define NEAR (200 * 48)
#define STALE (MCK_HZ / 20)

/* the FPGA's time at one of the processor's cycles, taken from the motion sensor's interrupts */
static volatile uint32_t time, cycles;
static volatile uint32_t mark;
static volatile bool marked;
static volatile uint8_t agreed, odd;

static uint32_t time_at(uint32_t c)
{
	return time + (c - cycles) * 2 / 5;
}

void fpga_clock_mark(void)
{
	mark = DWT->CYCCNT;
	marked = true;
}

void fpga_clock_set(uint32_t t)
{
	uint32_t m = portSET_INTERRUPT_MASK_FROM_ISR();
	uint32_t c = mark;
	int32_t off = (int32_t)(t - time_at(c));

	if (!marked) {
		portCLEAR_INTERRUPT_MASK_FROM_ISR(m);
		return;
	}

	marked = false;
	if (agreed && off > -NEAR && off < NEAR) {
		/* the interrupt is never early, but often late */
		time = t - (uint32_t)(off < 0 ? off - off / 8 : 0);
		cycles = c;
		odd = 0;

		if (agreed < 8)
			agreed++;
	} else if (!agreed || ++odd >= 3) {
		time = t;
		cycles = c;
		odd = 0;
		agreed = 1;
	}

	portCLEAR_INTERRUPT_MASK_FROM_ISR(m);
}

uint32_t fpga_clock_now(void)
{
	uint32_t m = portSET_INTERRUPT_MASK_FROM_ISR();
	uint32_t now = time_at(DWT->CYCCNT);

	portCLEAR_INTERRUPT_MASK_FROM_ISR(m);

	return now;
}

bool fpga_clock_good(void)
{
	return agreed >= 8 && DWT->CYCCNT - cycles < STALE;
}
