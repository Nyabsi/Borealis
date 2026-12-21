/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef I2C_H
#define I2C_H

#include "common.h"

bool i2c_probe(uint8_t addr);
void i2c_controller_init(void);
void i2c_start(void);
bool i2c_read(uint8_t addr, uint8_t reg, uint8_t *value);
bool i2c_write(uint8_t addr, uint8_t reg, uint8_t value);
uint8_t i2c_device(const char *name);
uint8_t i2c_address(uint8_t dev);
uint32_t i2c_speed_code(uint32_t hz);
uint8_t i2c_dev_read(uint8_t dev, uint8_t reg, void *to, uint32_t n);
uint8_t i2c_dev_write(uint8_t dev, uint8_t reg, const void *from, uint32_t n);

void i2c_init(void);

#endif
