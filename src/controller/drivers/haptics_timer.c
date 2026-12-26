/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "haptics_timer.h"
#include "board_def.h"
#include "debug.h"
#include "fpga_pins.h"
#include "pins.h"
#include "inputs.h"
#include "ticks.h"
#include "timer_manager.h"
#include "FreeRTOS.h"
#include "task.h"
#include "haptics_timer_types.h"

static struct {
	uint8_t pin; /* switches the motor's supply; 0 until set up */
	bool ready;
	float hz, duty;
	volatile uint32_t periods; /* still to do */
	uint16_t priority;
	volatile bool changed; /* new hz or duty, after this period */
	uint8_t out;           /* timer output */
} h;

static const struct note power_on[] = { { 0, 0, 0, 71, 1522 },
                                        { 0, 0, 0, 142, 1797 } };
static const struct note power_off[] = { { 0, 0, 0, 71, 1797 },
                                         { 0, 0, 0, 142, 1522 } };
/* Hz = 440 x 1.05946^(note + 12 x octave - 57) */
#define C7 2093.007080078125f
#define D7 2349.3212890625f
#define C5 523.251220703125f
static const struct note pairing[] = { { 7, 0, 0, 71, C7 },
                                       { 7, 2, 0, 142, D7 } };
static const struct note one[] = { { 5, 0, 0, 400, C5 } };
static const struct note two[] = { { 5, 0, 0, 100, C5 },
                                   { 0, 13, 0, 100, 0 },
                                   { 5, 0, 0, 100, C5 } };
static const struct song songs[5] = { { 2, power_on },
                                      { 2, power_off },
                                      { 2, pairing },
                                      { 1, one },
                                      { 3, two } };
#define NO_SONG 5
#define REST 13
static uint8_t playing = NO_SONG;
static uint32_t place;

static void song_step(void);

static void stopped(uint32_t arg);

static void stop(void)
{
	tick_cancel(stopped, 0);
	tm_irq(h.out, false);
	tm_stop(h.out);
#ifdef BOARD_HAPTICS_INDEX
	h.periods = 0;
#endif
}

static void stopped(uint32_t arg)
{
	(void)arg;
	stop();
}

static void go(void)
{
	int e;

	tick_cancel(stopped, 0);

	if ((e = tm_wave(h.out, true, h.duty, h.hz)) ||
	    (e = tm_repeat(h.out, h.periods > 1)) ||
	    (e = tm_irq(h.out, true)) || (e = tm_go(h.out)))
		debug_log("Haptics error: %d\n", e);
}

static void period_done(uint32_t events)
{
	(void)events;
	if (h.changed) {
		go();
		h.changed = false;
		return;
	}

	h.periods = h.periods - 1;
	if (h.periods == 0) {
		song_step();
		return;
	}

	if (h.periods < 2)
		tm_repeat(h.out, false);
}

static int setup(void)
{
	if (h.ready)
		return 0;

	/* on a tracker a pin that is no output */
	h.pin = (uint8_t)board_place(F_HAPTICS);
	h.out = (uint8_t)board_place(F_HAPTICS_OUT);
	if (h.out >= 12)
		return 1;

	/* where the board has the FPGA's pin 4, it is needed */
	if (board_place(F_FPGA_PIN_4) != -1 && !fpga_pins_ready())
		return 1;
	if (h.pin != 0xFF) {
		if (!pin_ready(h.pin))
			return 1;

		pin_set_active(h.pin, true);
	}

	tm_callback(h.out, 2, period_done); /* 2 at the end of a period */
	tm_irq(h.out, true);
	tm_stop(h.out);
	h.ready = true;

	return 0;
}

int haptics_timer_pulse(uint32_t us, uint32_t count, uint32_t between_us,
                        uint16_t priority)
{
	if (!h.ready && setup())
		return 1;
	if (h.periods && h.priority > priority)
		return 1;
	if (!count || !us) {
		stop();
		playing = NO_SONG;
		return 0;
	}

	if (count < 2) {
		if (us > 3999)
			us = 3999;

		between_us = 0;
	} else {
		if (us > between_us) {
			uint32_t t = us;

			us = between_us;
			between_us = t;
		}

		if (us >= 4000) {
			between_us = between_us + us - 3999;
			us = 3999;
		}
	}

	float hz = 1000000.0f / (float)(us + between_us),
	      duty = (float)us / (float)(us + between_us);

	uint32_t m = portSET_INTERRUPT_MASK_FROM_ISR();
	if (h.periods && h.priority == priority) {
		if (h.hz == hz && h.duty == duty) {
			h.changed = h.changed || h.periods == 1;
			h.periods = (h.changed ? 0 : 1) + count;
			h.priority = priority;
			portCLEAR_INTERRUPT_MASK_FROM_ISR(m);
			return 0;
		}

		if (count > 4 && !(h.hz < 10.0f) &&
		    h.hz * (float)count > hz * 10.0f) {
			h.hz = hz;
			h.duty = duty;
			h.periods = count;
			h.priority = priority;
			h.changed = true;
			portCLEAR_INTERRUPT_MASK_FROM_ISR(m);
			return 0;
		}
	}

	portCLEAR_INTERRUPT_MASK_FROM_ISR(m);
	stop();
	h.hz = hz;
	h.duty = duty;
	h.periods = count;
	h.priority = priority;
	h.changed = false;
	go();

	return 0;
}

static void song_step(void)
{
	if (playing < NO_SONG && place >= songs[playing].notes)
		playing = NO_SONG;
	if (playing >= NO_SONG) {
		tick_after(stopped, 1, true, 0);
		return;
	}

	const struct note *n = &songs[playing].note[place];
	float hz = n->hz, duty = 0.5f;

	if (n->note == REST) {
		hz = 10000.0f;
		duty = 0.0f;
	}

	h.hz = hz;
	h.duty = duty;
	h.periods = (uint32_t)((float)n->ms * hz / 1000.0f);
#ifdef BOARD_HAPTICS_INDEX
	h.priority = 0xFFFF;
#endif
	go();
	place++;
}

int haptics_timer_song(uint8_t which)
{
	if (!h.ready) {
		int e = setup();
		if (e)
			return e;
	}

	if (which >= NO_SONG || playing < NO_SONG)
		return 1;
	if (h.periods && h.priority >= 0xFFFF)
		return 1;

	stop();
	place = 0;
	playing = which;
	song_step();

	return 0;
}

bool haptics_timer_idle(void)
{
	return playing >= NO_SONG && h.periods == 0;
}

int haptics_timer_shutdown(void)
{
	if (h.pin == 0xFF || !pin_ready(h.pin))
		return 1;

	pin_set_active(h.pin, false);
	h.ready = false;

	return 0;
}
