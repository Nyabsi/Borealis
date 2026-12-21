/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "board_id.h"

void board_name_from_hwid(uint32_t hwid)
{
	(void)hwid;
}

const char *board_product(void)
{
	return "MIRAGE_CONTROLLER";
}

void board_hwid_settings(uint32_t hwid)
{
	(void)hwid;
}
