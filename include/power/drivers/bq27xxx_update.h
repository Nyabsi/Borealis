/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef BQ27XXX_UPDATE_H
#define BQ27XXX_UPDATE_H

#include "common.h"

bool bq27_update_refused(uint8_t type);
uint32_t bq27_apply_settings(void);
bool bq27_fs_begin(void);
bool bq27_fs_text(const uint8_t *text, uint32_t n);
void bq27_fs_end(void);

#endif
