/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "nrf52.h"
#include "debug.h"
#include "pins.h"
#include "radio.h"
#include "spi.h"
#include "FreeRTOS.h"
#include "task.h"

/* pin */
enum {
	CS = 15
};

/* in place of a message's length */
enum {
	BUSY = 0xFE,
	EMPTY = 0xFF
};

enum {
	FINE,
	AGAIN,
	BAD
};

#define TRIES 50

/* extra means each transfer starts with one more byte */
static bool listening, extra;

bool nrf52_listening(void)
{
	return listening;
}

void nrf52_set_listening(bool on)
{
	listening = on;
}

void nrf52_set_extra(bool on)
{
	extra = on;
}

static void deselect(void)
{
	pin_set_active(CS, false);
}

static int look(uint8_t *in, uint32_t got, uint32_t *length)
{
	uint8_t n = in[0];

	if (n == 0xFD || n == EMPTY)
		return FINE;
	if (n == BUSY)
		return AGAIN;
	if (n > NRF52_MOST)
		return BAD;
	if (n > got) {
		const struct spi_part rx[2] = { { in + got, n - got },
		                                { 0, 0 } };

		if (!spi_transfer(SPI_RADIO, rx, 0))
			return BAD;
	}

	*length = n;
	return FINE;
}

bool nrf52_send(uint8_t what, const void *data, uint32_t n)
{
	uint8_t none = 0xFF, first,
		in[NRF52_MOST + 4] __attribute__((aligned(4)));
	struct spi_part tx[3] = { { &what, 1 }, { 0, 0 }, { 0, 0 } },
			rx[3] = { { 0, 0 } };
	uint32_t total = 1, length = 0, i = 0;
	int tries = TRIES, r = FINE;
	bool ok = true;

	if (!listening || !spi_lock(SPI_RADIO))
		return false;
	if (n) {
		tx[1] = (struct spi_part){ data, n };
		total = n + 1;
	} else if (extra) {
		tx[1] = (struct spi_part){ &none, 1 };
		total = 2;
	}

	if (extra) {
		rx[i++] = (struct spi_part){ &first, 1 };
		total--;
	}

	rx[i++] = (struct spi_part){ in, total };
	rx[i] = (struct spi_part){ 0, 0 };

	do {
		tries--;
		ok = spi_transfer(SPI_RADIO, rx, tx);
		if (!ok) {
			r = BAD;
			break;
		}

		r = look(in, total, &length);
		if (r == AGAIN)
			deselect();
	} while (tries > 0 && r == AGAIN);
	taskYIELD();

	if ((!tries && r) || !ok) {
		debug_log("RF: failed to send: %d %d %d (%d retries)\n", tries,
		          r, !ok, TRIES);
		ok = false;
	} else if (length)
		radio_received(in + 1, length - 1);

	deselect();
	spi_unlock(SPI_RADIO);

	return ok;
}

__attribute__((noinline)) bool nrf52_receive(uint8_t *in)
{
	uint8_t first;
	struct spi_part rx[3] = { { 0, 0 } };
	int tries = TRIES, r, i = 0;
	bool ok = true;

	if (!listening || !spi_lock(SPI_RADIO))
		return false;
	if (extra)
		rx[i++] = (struct spi_part){ &first, 1 };

	rx[i++] = (struct spi_part){ in, NRF52_MOST };
	rx[i] = (struct spi_part){ 0, 0 };

	do {
		if (!spi_transfer(SPI_RADIO, rx, 0) || in[0] == 0xFD ||
		    in[0] == EMPTY)
			r = BAD;
		else if (in[0] == BUSY) {
			r = AGAIN;
			deselect();
		} else
			r = FINE;
	} while (--tries > 0 && r == AGAIN);
	if (r) {
		debug_log("RF: failed to recv: %d, %d\n", r, tries);
		ok = false;
	}

	deselect();
	spi_unlock(SPI_RADIO);

	return ok;
}
