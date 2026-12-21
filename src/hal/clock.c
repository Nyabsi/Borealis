/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "clock.h"
#include <pmc.h>
#include <efc.h>
#include <system_samg55.h>

static bool sysclk_done;
static bool use_bypass; /* the module has a 32 kHz oscillator */

static void sysclk_init_once(void)
{
	if (sysclk_done)
		return;

	system_init_flash(120000000);
	pmc_switch_sclk_to_32kxtal(use_bypass ? PMC_OSC_BYPASS : PMC_OSC_XTAL);

	/* the PLL below and the USB one are set for the crystal's rate */
	while (!pmc_osc_is_ready_32kxtal()) {
	}

	pmc_disable_pllack(); /* the PLL has to be stopped first */
	PMC->CKGR_PLLAR = CKGR_PLLAR_MULA(3662 - 1) |
	                  CKGR_PLLAR_PLLACOUNT(0x3f) | CKGR_PLLAR_PLLAEN(1);

	while (!pmc_is_locked_pllack()) {
	}

	pmc_switch_mck_to_pllack(PMC_MCKR_PRES_CLK_1);
	SystemCoreClockUpdate();
	system_init_flash(MCK_HZ);
	sysclk_done = true;
}

static bool pll_from_calibrated_rc(void)
{
	if (SUPC->SUPC_SR & SUPC_SR_OSCSEL)
		return false;

	uint32_t id[13];
	efc_perform_read_sequence(EFC, EFC_FCMD_STUI, EFC_FCMD_SPUI, id, 13);
	uint32_t mul = 120000000u / (uint16_t)id[12];

	pmc_disable_pllack();
	PMC->CKGR_PLLAR = (((mul - 1) << 16) & 0x1FFFFFFFu) |
	                  CKGR_PLLAR_PLLACOUNT(0x3f) | CKGR_PLLAR_PLLAEN(1);

	while (!pmc_is_locked_pllack()) {
	}

	pmc_mck_set_source(PMC_MCKR_CSS_PLLA_CLK);
	SystemCoreClock = mul * (uint16_t)id[12];

	return true;
}

void clock_init_first(void)
{
	if (!pll_from_calibrated_rc())
		sysclk_init_once();
}

void clock_use_bypass(void)
{
	use_bypass = true;
}

void clock_init_final(void)
{
	sysclk_init_once();
}
