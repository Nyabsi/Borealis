/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef USERDATA_H
#define USERDATA_H

#include "common.h"

void userdata_command(int argc, char **argv);
bool userdata_begin(void);
uint32_t userdata_size(void);
bool userdata_piece(const uint8_t **p);
bool userdata_next(void);
bool userdata_seek(uint32_t at);
bool userdata_write(const uint8_t *r, uint32_t n);
bool userdata_update_start(void);
bool userdata_update_write(const uint8_t *data, uint32_t n);
bool userdata_update_finish(uint32_t check);
void userdata_life_start(void);
void userdata_life_second(void);

#endif
