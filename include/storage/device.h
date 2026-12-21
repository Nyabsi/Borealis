/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef DEVICE_H
#define DEVICE_H

#include "common.h"

struct device;

struct device_driver {
	uint32_t one;
	uint32_t (*start)(struct device *), (*open)(struct device *),
		(*close)(struct device *);
	uint32_t (*read)(struct device *, uint32_t at, uint32_t n, void *to,
	                 uint32_t *got);
	uint32_t (*write)(struct device *, uint32_t at, uint32_t n,
	                  const void *from, uint32_t *done);
	uint32_t (*erase)(struct device *, uint32_t at, uint32_t n,
	                  uint32_t *done);
	uint32_t (*control)(struct device *, uint32_t what, uint32_t n,
	                    void *out);
	uint32_t (*size)(struct device *, uint32_t *bytes);
	uint32_t last;
};

struct device {
	const char *name;
	uint32_t on, kind, base, size, opened;
	void *state;
	const struct device_driver *driver;
};

void device_start(void);
int8_t device_open(const char *name);
uint32_t device_close(int8_t i);
uint32_t device_read(int8_t i, uint32_t at, uint32_t n, void *to,
                     uint32_t *got);
uint32_t device_write(int8_t i, uint32_t at, uint32_t n, const void *from,
                      uint32_t *done);
uint32_t device_erase(int8_t i, uint32_t at, uint32_t n, uint32_t *done);

/* for the flash_mcu device */
enum {
	FLASH_UNLOCK,
	FLASH_ERASES, /* how many bytes at a time */
	FLASH_WRITES,
	FLASH_ADDRESS /* of an offset */
};

/* for the ice40_config device */
enum {
	ICE40_PINS,
	ICE40_FREE,
	ICE40_BUSY,
	ICE40_DONE,
	ICE40_CRESET_ON,
	ICE40_CRESET_OFF,
	ICE40_RESET_ON,
	ICE40_RESET_OFF,
	ICE40_BEGIN,
	ICE40_END
};

uint32_t device_control(int8_t i, uint32_t what, uint32_t n, void *out);
uint32_t device_size(int8_t i, uint32_t *size);

#endif
