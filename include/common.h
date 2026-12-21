/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef COMMON_H
#define COMMON_H

#include <samg55.h>
#include <stdbool.h>
#include <stdint.h>

#define MCK_HZ 119996416u /* 32768 Hz * 3662 */

_Noreturn void check_failed(const char *file, uint32_t line);
#define ASSERT_FAILED() check_failed(__FILE_NAME__, __LINE__)
#define FAIL_IF(cond)                    \
	do {                             \
		if (cond)                \
			ASSERT_FAILED(); \
	} while (0)

#endif
