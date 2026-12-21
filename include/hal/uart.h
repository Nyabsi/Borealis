/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef UART_H
#define UART_H

#include "common.h"

void uart_init(void);
int uart_put(char c);
bool uart_key(uint8_t *c);

#endif
