/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef CIRQUE_TYPES_H
#define CIRQUE_TYPES_H

#include "common.h"
#include "cirque.h"
#include "spi.h"
#include "FreeRTOS.h"
#include "queue.h"

/* one SPI exchange */
struct cq_slot {
	uint8_t head[2];
	struct spi_part rx[3], tx[3];
};

struct cq_dev {
	uint8_t index, spi, pin, asleep;
	struct cq_slot slots[4];
	uint8_t slot;
	QueueHandle_t queue; /* lists waiting */
	StaticQueue_t qs;
	uint8_t qspace[4 * sizeof(struct cirque_req)];
	volatile uint8_t flying; /* measurements written and not yet answered */
	struct cirque_req ring[4]; /* lists a sending, b awaited, c answered */
	uint8_t a, b, c;           /* place in the ring */
	uint8_t a_at, b_at, c_at;  /* place in that list */
	uint32_t last;             /* when something was last sent */
	uint8_t first[0x18];       /* the measurement that sets the chip up */
	uint8_t full;              /* "queue full" has been said */
	void (*on_ready)(uint8_t pin); /* never called */
};

#endif
