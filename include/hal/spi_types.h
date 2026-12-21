/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef SPI_TYPES_H
#define SPI_TYPES_H

#include "common.h"

struct job {
	uint8_t dev;
	const struct spi_part *rx, *tx;
	void (*done)(void *);
	void *arg;
};

#endif
