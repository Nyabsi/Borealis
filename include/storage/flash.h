/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef FLASH_H
#define FLASH_H

#include "common.h"
#include "device.h"

void flash_start(void);
bool flash_save_erase(uint32_t addr, uint32_t n);
bool flash_save(uint32_t addr, const void *data, uint32_t n);

uint32_t flash_mcu_start(struct device *d);
extern const struct device_driver flash_mcu_driver;

#endif
