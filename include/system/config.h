/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef CONFIG_H
#define CONFIG_H

#include "common.h"

enum {
	CONFIG_LOAD_FAILED = 2
};

void config_board_defaults(void);
void config_load(void);
extern uint8_t work_area[0x8000];
uint32_t config_int(const char *name, uint32_t otherwise);
void config_set(const char *name, uint32_t v);
void config_set_float(const char *name, float v);
void config_remove(const char *name);
void config_print(void);
float config_float(const char *name, float otherwise);
const char *config_text(const char *name);
uint32_t config_get_text(const char *name, char *to, uint32_t n);
bool config_has(const char *name);
bool config_listen(void (*f)(uint32_t), uint32_t events);
void config_tell_load_failed(void);

#endif
