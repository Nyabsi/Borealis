/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef SPI_BUS_H
#define SPI_BUS_H

#include "common.h"

void spi_pins_off(void);
void spi_bus_init(unsigned bus);
bool spi_bus_started(unsigned bus);

#endif
