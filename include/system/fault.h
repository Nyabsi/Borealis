/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef FAULT_H
#define FAULT_H

#include "common.h"

void halt(void);
_Noreturn void check_failed(const char *file, uint32_t line);
void fault_bus(const uint32_t *frame);
void fault_memory(const uint32_t *frame);
void fault_usage(const uint32_t *frame);
void fault_hard(const uint32_t *frame);

void fault_traps_init(void);

#endif
