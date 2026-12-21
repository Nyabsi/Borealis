/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "timer_manager.h"
#include "alarm.h"
#include "board_def.h"
#include "debug.h"
#include "fault.h"
#include "pins.h"
#include <pmc.h>
#include <tc.h>
#include "FreeRTOS.h"
#include "task.h"
#include "timer_manager_types.h"

static const struct timer_entry board[] = { BOARD_TIMERS };

static struct {
	const struct timer_entry *list;
	uint32_t count;
	struct channel ch[6];
} tm;

static uint8_t channel_of(uint8_t output)
{
	FAIL_IF(output >= 12);
	return output >> 1;
}

static uint8_t out_a(uint8_t ch)
{
	return (uint8_t)(ch << 1) & 0xFE;
}

static uint8_t out_b(uint8_t ch)
{
	return (uint8_t)((ch << 1) + 1);
}

static const struct timer_entry *entry(uint8_t ch)
{
	FAIL_IF(ch >= 6);
	for (uint8_t i = 0; i < tm.count; i++)
		if (tm.list[i].channel == ch)
			return &tm.list[i];
	return 0;
}

static const struct timer_entry *entry_of(uint8_t output)
{
	FAIL_IF(output >= 12);
	return entry(channel_of(output));
}

static struct channel *state_of(uint8_t output)
{
	FAIL_IF(output >= 12);
	return &tm.ch[channel_of(output)];
}

static struct output *sub(uint8_t output)
{
	uint8_t ch = channel_of(output);
	return out_a(ch) == output ? &tm.ch[ch].a : &tm.ch[ch].b;
}

static bool known(uint8_t output)
{
	if (output >= 12)
		return false;

	uint8_t ch = channel_of(output);
	for (uint8_t i = 0; i < tm.count; i++)
		if (tm.list[i].channel == ch)
			return true;
	return false;
}

static Tc *block(uint8_t ch)
{
	return ch < 3 ? TC0 : TC1;
}

static uint32_t in_block(uint8_t ch)
{
	return ch < 3 ? ch : ch - 3u;
}

static TcChannel *regs(uint8_t ch)
{
	return &block(ch)->TC_CHANNEL[in_block(ch)];
}

static volatile uint32_t *mode_as_counted(uint8_t ch)
{
	return (volatile uint32_t *)((uint32_t)block(ch) + ((uint32_t)ch << 6) +
	                             4);
}

static int use(uint8_t ch)
{
	if (entry(ch)->mode == 0)
		*mode_as_counted(ch) |= TC_CMR_WAVE;

	pmc_enable_periph_clk(ch + 0x17u);
	return 0;
}

static int release(uint8_t ch)
{
	if (tm.ch[ch].a.running || tm.ch[ch].b.running)
		return 1;
	if (entry(ch)->mode == 0)
		*mode_as_counted(ch) &= ~TC_CMR_WAVE;

	pmc_disable_periph_clk(ch + 0x17u);
	return 0;
}

static uint32_t waveform(uint8_t mode)
{
	switch (mode) {
	case 0:
		return 0x0909C400; /* count up to C; A high from A to C, B high from B to C */
	case 1:
		return 0x00A99200;
	case 2:
		return 0xC000;
	case 3:
		return 0x8040;
	}

	return 1;
}

static void set_mode(uint8_t ch, uint32_t mode)
{
	tc_init(block(ch), in_block(ch), mode);
}

static uint32_t status(uint8_t ch)
{
	return regs(ch)->TC_SR;
}

static float clock_hz(uint32_t select)
{
	static const uint8_t shift[4] = { 1, 3, 5, 7 };

	return (select & 7) < 4 ?
	               (float)(SystemCoreClock >> shift[select & 7]) :
	               (float)SystemCoreClock;
}

static float channel_clock(uint8_t ch)
{
	return clock_hz(regs(ch)->TC_CMR);
}

static bool reaches(float hz, float clock)
{
	return hz < clock && clock / 65535.0f < hz;
}

static bool fits(uint8_t ch, float hz)
{
	return reaches(hz, (float)(uint32_t)channel_clock(ch));
}

static bool choose_clock(uint8_t ch, float hz)
{
	for (uint32_t select = 0; select < 4; select++) {
		if (!reaches(hz, (float)(uint32_t)clock_hz(select)))
			continue;

		set_mode(ch, (waveform(entry(ch)->mode) & ~7u) | select);
		return true;
	}

	debug_log("TM: No source clock to generate %02f Hz\n", (double)hz);
	return false;
}

int tm_wave(uint8_t output, bool anew, float duty, float hz)
{
	if (!known(output))
		return 1;

	const struct timer_entry *e = entry_of(output);
	struct channel *st = state_of(output);
	uint8_t ch = e->channel;

	if (e->mode != 0)
		return 1;

	bool is_a = out_a(ch) == output, is_b = out_b(ch) == output;
	bool fresh = !(!anew && st->set_up && (st->a.running || st->b.running));
	bool ok;

	use(ch);
	if (fresh)
		ok = choose_clock(ch, hz);
	else
		ok = fits(ch, hz);
	if (!ok) {
		release(ch);
		return 1;
	}

	TcChannel *r = regs(ch);
	st->a.duty = is_a ? duty : st->a.duty;
	st->b.duty = is_b ? duty : st->b.duty;
	float clock = channel_clock(ch);
	uint32_t rc = fresh ? (uint32_t)(clock / hz) : r->TC_RC;
	uint32_t ra = (uint32_t)((1.0f - st->a.duty) * (float)rc),
		 rb = (uint32_t)((1.0f - st->b.duty) * (float)rc);
	r->TC_RA = ra ? ra : 1;
	r->TC_RB = rb ? rb : 1;
	r->TC_RC = rc;
	st->set_up = true;
	release(ch);

	return 0;
}

int tm_repeat(uint8_t output, bool on)
{
	if (!known(output))
		return 1;

	uint8_t ch = entry_of(output)->channel;
	struct channel *st = &tm.ch[ch];
	TcChannel *r = regs(ch);

	if (out_a(ch) == output && st->b.running)
		return 1;
	if (out_b(ch) == output && st->a.running)
		return 1;

	use(ch);
	r->TC_CMR = on ? r->TC_CMR & ~TC_CMR_CPCDIS : r->TC_CMR | TC_CMR_CPCDIS;
	release(ch);

	return 0;
}

int tm_callback(uint8_t output, uint8_t events, void (*f)(uint32_t))
{
	if (!known(output))
		return 1;

	const struct timer_entry *e = entry_of(output);
	FAIL_IF(e->channel >= 6);
	IRQn_Type irq = (IRQn_Type)(int8_t)(e->channel + 0x17);
	struct output *o = sub(output);
	NVIC_SetPriority(irq, e->priority);
	NVIC_ClearPendingIRQ(irq);
	o->f = f;
	o->events = events;
	NVIC_EnableIRQ(irq);

	return 0;
}

static int irq_apply(uint8_t ch)
{
	struct output *a = &tm.ch[ch].a, *b = &tm.ch[ch].b;
	TcChannel *r = regs(ch);
	uint32_t mask = 0;

	if (a->irq)
		mask = ((a->events & 1) ? TC_IER_CPAS : 0) |
		       (((uint32_t)a->events << 3) & TC_IER_CPCS) |
		       ((a->events >> 3) & 1) |
		       (((uint32_t)a->events << 5) & TC_IER_ETRGS);
	if (b->irq)
		mask |= ((b->events & 1) ? TC_IER_CPBS : 0) |
		        (((uint32_t)b->events << 3) & TC_IER_CPCS) |
		        ((b->events >> 3) & 1) |
		        (((uint32_t)b->events << 5) & TC_IER_ETRGS);

	r->TC_IDR = ~mask;
	r->TC_IER = mask;
	release(ch);

	return 0;
}

int tm_irq(uint8_t output, bool on)
{
	if (!known(output))
		return 1;

	struct output *o = sub(output);
	uint8_t ch = entry_of(output)->channel;
	o->irq = on;

	return irq_apply(ch);
}

static void to_timer(uint8_t pin, bool on)
{
	pin_select(pin, on);
	pin_setup(pin);
}

int tm_go(uint8_t output)
{
	if (!known(output))
		return 1;

	uint8_t ch = channel_of(output);
	struct channel *st = state_of(output);
	const struct timer_entry *e = entry_of(output);
	uint8_t pin = PIN_NONE;

	if (!st->set_up)
		return 1;
	if (out_a(ch) == output) {
		st->a.running = true;
		pin = e->pin_a;
	} else if (out_b(ch) == output) {
		st->b.running = true;
		pin = e->pin_b;
	}

	if (pin != PIN_NONE)
		to_timer(pin, true);

	use(ch);
	regs(ch)->TC_CCR = TC_CCR_CLKEN | TC_CCR_SWTRG;

	return 0;
}

int tm_stop(uint8_t output)
{
	if (!known(output))
		return 1;

	uint8_t ch = channel_of(output);
	struct channel *st = state_of(output);
	const struct timer_entry *e = entry_of(output);
	uint8_t pin = PIN_NONE;

	if (!st->a.running && !st->b.running)
		return 0;

	uint32_t m = portSET_INTERRUPT_MASK_FROM_ISR();
	if (out_a(ch) == output) {
		st->a.running = false;
		pin = e->pin_a;
	} else if (out_b(ch) == output) {
		st->b.running = false;
		pin = e->pin_b;
	}

	use(ch);
	if (!st->a.running && !st->b.running) {
		regs(ch)->TC_CCR = TC_CCR_CLKDIS;
		(void)status(ch);
	}

	release(ch);
	if (pin != PIN_NONE) {
		to_timer(pin, false);
		pin_set_active(pin, false);
	}

	portCLEAR_INTERRUPT_MASK_FROM_ISR(m);
	return 0;
}

static void interrupt(uint8_t ch)
{
	FAIL_IF(ch >= 6);
	struct channel *st = &tm.ch[ch];
	uint32_t sr = status(ch);

	for (uint8_t i = 0; i < tm.count; i++) {
		if (tm.list[i].channel != ch || tm.list[i].mode != 3)
			continue;
		if (st->a.running)
			tm_stop(out_a(ch));
		if (st->b.running)
			tm_stop(out_b(ch));
	}

	uint32_t common = ((sr >> 3) & 2) | ((sr & TC_SR_COVFS) ? 8 : 0) |
	                  ((sr >> 5) & 4);
	uint32_t ea = ((sr >> 2) & 1) | common, eb = ((sr >> 3) & 1) | common;
	if ((st->a.events & ea) && st->a.irq && st->a.f)
		st->a.f(ea);
	if ((st->b.events & eb) && st->b.irq && st->b.f)
		st->b.f(eb);
}

void TC0_Handler(void)
{
	interrupt(0);
}

void TC1_Handler(void)
{
	interrupt(1);
}

void TC2_Handler(void)
{
	if (!alarm_interrupt())
		interrupt(2);
}

void TC3_Handler(void)
{
	interrupt(3);
}

void TC4_Handler(void)
{
	interrupt(4);
}

void TC5_Handler(void)
{
	interrupt(5);
}

uint8_t tm_output_of_pin(uint8_t pin)
{
	switch (pin == PIN_NONE ? 0xFF : pin_hw(pin)) {
	case 0x00:
		return 0;
	case 0x01:
		return 1;
	case 0x17:
		return 2;
	case 0x10:
		return 3;
	case 0x15:
		return 4;
	case 0x16:
		return 5;
	}

	return 12;
}

static void check_pin(uint8_t output, uint8_t pin)
{
	(void)sub(output);
	uint8_t hw = pin == PIN_NONE ? 0xFF : pin_hw(pin);
	static const uint8_t on[6] = { 0x00, 0x01, 0x17, 0x10, 0x15, 0x16 };
	FAIL_IF(hw != 0xFF && !(output < 6 && on[output] == hw));
}

int tm_init(const struct timer_entry *list, uint32_t count);

__attribute__((noinline)) int tm_init(const struct timer_entry *list,
                                      uint32_t count)
{
	tm.list = list;
	tm.count = count;
	for (uint8_t i = 0; i < tm.count; i++) {
		const struct timer_entry *e = &tm.list[i];
		uint8_t ch = e->channel;

		use(ch);
		set_mode(ch, waveform(tm.list[i].mode));
		release(ch);
		check_pin(out_a(ch), e->pin_a);
		check_pin(out_b(ch), e->pin_b);
	}

	return 0;
}

void timer_init(void)
{
	tm_init(board, sizeof board / sizeof *board);
}
