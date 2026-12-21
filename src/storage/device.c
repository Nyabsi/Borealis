/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "device.h"
#include "board_def.h"
#include "spiflash.h"
#include "spi_bus.h"
#include "debug.h"
#include "fault.h"
#include "flash.h"
#include "ice40_cfg.h"
#include <string.h>

static struct device devices[] = {
	{ "flash_mcu", 1, 1, 0x400000, 0x80000, 0, 0, &flash_mcu_driver },
#ifdef BOARD_SPI_FLASH
	{ "spi_flash", 1, 3, 0, 0, 0, 0, &spiflash_driver },
#endif
	{ "ice40_cfg", 1, 2, 0, 0, 0, 0, &ice40_driver },
};
static uint32_t count;

void device_start(void)
{
	count = sizeof devices / sizeof *devices;
	debug_log("Devices:\n");

	for (uint32_t i = 0; i < count; i++) {
		struct device *d = &devices[i];
		const struct device_driver *v = d->driver;
#ifdef BOARD_SPI_FLASH
		if (v == &spiflash_driver)
			/* the SPI flash's start is the bus's first use */
			spi_bus_init(0);
#endif
		if (d->on != 1 || !v)
			continue;
		if (v->start && v->read && v->write && v->open && v->close)
			v->start(d);
	}

	debug_log("\n");
}

int8_t device_open(const char *name)
{
	int8_t found = -1;

	for (uint32_t i = 0; i < count; i++) {
		struct device *d = &devices[i];
		if (strcmp(d->name, name) || !d->driver || d->on != 1)
			continue;
		if (!d->driver->open)
			return -1;
		if (d->driver->open(d) == 0)
			found = (int8_t)i;
	}

	return found;
}

static struct device *device(int8_t i)
{
	return (uint32_t)(int32_t)i < count && devices[i].driver ? &devices[i] :
	                                                           0;
}

uint32_t device_close(int8_t i)
{
	struct device *d = device(i);
	if (!d)
		return 6;
	return d->driver->close ? d->driver->close(d) : 9;
}

uint32_t device_read(int8_t i, uint32_t at, uint32_t n, void *to, uint32_t *got)
{
	struct device *d = device(i);
	if (!d)
		return 6;
	return d->driver->read ? d->driver->read(d, at, n, to, got) : 9;
}

uint32_t device_write(int8_t i, uint32_t at, uint32_t n, const void *from,
                      uint32_t *done)
{
	struct device *d = device(i);
	if (!d)
		return 6;
	return d->driver->write ? d->driver->write(d, at, n, from, done) : 9;
}

uint32_t device_erase(int8_t i, uint32_t at, uint32_t n, uint32_t *done)
{
	struct device *d = device(i);
	if (!d)
		return 6;
	return d->driver->erase ? d->driver->erase(d, at, n, done) : 4;
}

__attribute__((used, retain)) uint32_t device_control(int8_t i, uint32_t what,
                                                      uint32_t n, void *out)
{
	struct device *d = device(i);
	if (!d)
		return 6;
	return d->driver->control ? d->driver->control(d, what, n, out) : 4;
}

uint32_t device_size(int8_t i, uint32_t *size)
{
	struct device *d = device(i);
	uint32_t v = 0;

	if (!d)
		return 6;
	if (!size)
		return 2;
	if (!d->driver->size)
		return 4;

	d->driver->size(d, &v);
	*size = v;
	return 0;
}
