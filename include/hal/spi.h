/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef SPI_H
#define SPI_H

#include "common.h"

enum {
	SPI_FLASH,
	SPI_IMU,
	SPI_FPGA,
	SPI_ICE40,
	SPI_RADIO,
	SPI_MAPPED,
	SPI_CIRQUE,
	SPI_IMU_FAST,
	SPI_IMU_OTHER,
	SPI_CIRQUE_1,
	SPI_NONE = 0xFF
};

bool spi_lock(uint8_t dev);
void spi_unlock(uint8_t dev);
extern const uint8_t spi_ones[256];

struct spi_part {
	const void *data;
	uint32_t n;
};

void spi_start(void);
uint8_t spi_find(const char *name);
const char *spi_name(unsigned i, unsigned *on_bus);
bool spi_transfer(uint8_t dev, const struct spi_part *rx,
                  const struct spi_part *tx);
uint32_t spi_transfer_code(uint8_t dev, const struct spi_part *rx,
                           const struct spi_part *tx);
uint32_t spi_queue_code(uint8_t dev, const struct spi_part *rx,
                        const struct spi_part *tx, void (*done)(void *),
                        void *arg);
bool spi_queue(uint8_t dev, const struct spi_part *rx,
               const struct spi_part *tx, void (*done)(void *), void *arg);
uint8_t spi_ready_pin(uint8_t dev);
uint8_t spi_select_pin(uint8_t dev);

void spi_when_quiet(unsigned except, void (*f)(void));

#endif
