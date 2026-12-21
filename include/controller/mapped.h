/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef MAPPED_H
#define MAPPED_H

#include "board_def.h"
#include "common.h"

#ifdef BOARD_MAPPED
void mapped_start(void);
uint8_t mapped_poll(void (*report)(const uint8_t *));
void mapped_pulse(uint32_t us, uint32_t count, uint32_t between_us,
                  uint16_t priority);
void mapped_song(uint8_t which);
void mapped_radio_event(uint32_t e);
void mapped_usb_event(uint32_t e);
bool mapped_write(const uint8_t *data, uint8_t n);
bool mapped_read(uint8_t *to, uint8_t *n);
uint32_t mapped_version(void);
bool mapped_update_start(void);
bool mapped_update_piece(const uint8_t *data, uint32_t n);
bool mapped_update_finish(uint32_t check);
void mapped_update_stop(void);
uint32_t mapped_update_run(void);
#else
static inline void mapped_start(void)
{
}

static inline uint8_t mapped_poll(void (*report)(const uint8_t *))
{
	(void)report;
	return 0;
}

static inline void mapped_pulse(uint32_t us, uint32_t count,
                                uint32_t between_us, uint16_t priority)
{
	(void)us, (void)count, (void)between_us, (void)priority;
}

static inline void mapped_song(uint8_t which)
{
	(void)which;
}

static inline void mapped_radio_event(uint32_t e)
{
	(void)e;
}

static inline void mapped_usb_event(uint32_t e)
{
	(void)e;
}

static inline bool mapped_write(const uint8_t *data, uint8_t n)
{
	(void)data, (void)n;
	return false;
}

static inline bool mapped_read(uint8_t *to, uint8_t *n)
{
	(void)to;
	*n = 0;
	return false;
}

static inline uint32_t mapped_version(void)
{
	return 0;
}

static inline bool mapped_update_start(void)
{
	return false;
}

static inline bool mapped_update_piece(const uint8_t *data, uint32_t n)
{
	(void)data, (void)n;
	return false;
}

static inline bool mapped_update_finish(uint32_t check)
{
	(void)check;
	return false;
}

static inline void mapped_update_stop(void)
{
}

static inline uint32_t mapped_update_run(void)
{
	return 1;
}
#endif

#endif
