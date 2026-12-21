/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef RADIO_TEST_H
#define RADIO_TEST_H

#include "common.h"

bool radio_test(uint8_t what, const uint8_t *data, uint32_t n,
                void (*result)(uint8_t, const uint8_t *));
bool radio_test_start(void (*result)(uint8_t, const uint8_t *));
void radio_test_stop(void);
void radio_test_ready(void);
void radio_test_reset(void);
void radio_test_result(uint8_t what, const uint8_t *data);

#endif
