/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef FAULT_TYPES_H
#define FAULT_TYPES_H

#include "common.h"

struct fault {
	uint32_t r0, r1, r2, r3, r12, lr, pc, psr, status, address;
};

#endif
