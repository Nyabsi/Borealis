/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef FLASH_REGIONS_H
#define FLASH_REGIONS_H

#include "common.h"

struct region {
	uint32_t id;
	char name[12];
	uint32_t magic, offset, addr, size, used, crc;
};

enum {
	R_BOOTLOADER,
	R_ICE40,
	R_APPLICATION,
	R_DATA_STORE,
	R_STORED_CONF,
	R_DESCRIPTORS,
	R_HARDWARE_ID,
	R_SCRATCHPAD,
	R_RESERVED
};

uint32_t region_get(uint8_t i, struct region *r);
uint32_t region_size(uint32_t i, uint32_t *size);
uint32_t region_set(uint8_t i, const struct region *r);
uint32_t regions_start(void);
void regions_show(void);
uint32_t region_clear(uint8_t i);
bool region_copy(uint8_t to, uint8_t from);

#endif
