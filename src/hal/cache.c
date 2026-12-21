/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "cache.h"

void cache_init(void)
{
	CMCC->CMCC_CTRL = 0;
	CMCC->CMCC_MCFG = 2;
	CMCC->CMCC_CFG = (CMCC->CMCC_CFG & ~CMCC_CFG_PRGCSIZE_Msk) |
	                 CMCC_CFG_PRGCSIZE(3);
	CMCC->CMCC_CTRL = 0;

	while (CMCC->CMCC_SR & 1u) {
	}

	CMCC->CMCC_MAINT0 = 1; /* invalidate all */
	CMCC->CMCC_CTRL = 1;
}
