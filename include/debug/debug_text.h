/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef DEBUG_TEXT_H
#define DEBUG_TEXT_H

#include "common.h"

void debug_text_init(void);
void debug_text_put(char c);
bool debug_text_empty(uint8_t reader);
uint16_t debug_text_waiting(uint8_t reader);
uint32_t debug_text_read(uint8_t reader, uint8_t *to, uint32_t most);
void debug_text_rewind(uint8_t reader, uint16_t characters);
uint16_t debug_text_size(void);

#endif
