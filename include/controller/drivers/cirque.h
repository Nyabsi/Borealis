/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef CIRQUE_H
#define CIRQUE_H

#include "common.h"
#include "trackpad.h"

struct cirque_req {
	uint8_t *list;
	uint8_t n, kind;
	void (*done)(uint32_t failed, void *arg);
	void *arg;
};

uint8_t cirque_start(uint8_t spi);
bool cirque_send(uint8_t dev, const struct cirque_req *r);
void cirque_pack(const struct tp_chip *c, uint8_t *out, uint32_t kind);
void cirque_irq(uint8_t pin);

#endif
