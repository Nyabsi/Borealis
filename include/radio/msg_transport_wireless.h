/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef MSG_TRANSPORT_WIRELESS_H
#define MSG_TRANSPORT_WIRELESS_H

#include "common.h"

enum {
	KIND_BUTTONS = 0,
	KIND_CONTROLLER = 1,
	KIND_MAPPED = 2
};

bool radio_send(unsigned channel, const uint8_t *data, uint32_t n);
void radio_reply(const uint8_t *data, uint32_t n);
bool radio_reports(uint8_t kind);
bool radio_report_kind(uint8_t kind);

#endif
