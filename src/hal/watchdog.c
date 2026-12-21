/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "watchdog.h"
#include "fault.h"
#include <wdt.h>

void watchdog_init(void)
{
	uint32_t v = wdt_get_timeout_value(3000u * 1000u, 0x8000);

	FAIL_IF(v == WDT_INVALID_ARGUMENT);
	wdt_init(WDT, WDT_MR_WDRSTEN | WDT_MR_WDRPROC | WDT_MR_WDDBGHLT,
	         (uint16_t)v, (uint16_t)v);
}
