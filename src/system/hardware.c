/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "hardware.h"
#include "board_def.h"
#include "buttons.h"
#include "stored_config.h"
#include "i2c.h"
#include "spi_bus.h"
#include "uart.h"
#include "clock.h"
#include "config.h"
#include "adc.h"
#include "stopwatch.h"
#include "debug.h"
#include "flash.h"
#include "flash_regions.h"
#include "led.h"
#include "led_policy.h"
#include "pins.h"
#include "power.h"
#include "recovery.h"
#include "shell_commands.h"
#include "spi.h"
#include "timer_manager.h"
#include "identity.h"
#include "board_id.h"
#include <pmc.h>
#include "FreeRTOS.h"

static void board_init(void)
{
	board_name_from_hwid(identity_hwid());
	pins_init();
	uart_init();
	stopwatch_init();
	debug_printf("\nWatchman v3 %s Version: %d Date: %s Git: %s HWID: %x\n",
	             "Application", (int)identity_firmware_version(), built(),
	             "borealis", (unsigned)identity_hwid());
	debug_log("Board: 0x%x %s\n", (unsigned)identity_hwid(),
	          board_product());
	config_board_defaults();
	i2c_init();
	timer_init();
	led_board_start();
	adc_init_hw();
	buttons_irqs();
	buttons_start(); /* before the stored settings, so only the board's defaults apply */
	spi_pins_off();
	spi_start();    /* device_start() needs its locks and queues */
	power_create(); /* starts the power policy when it first runs */
	device_start();
#if BOARD_SLCK_BYPASS
	clock_use_bypass();
#endif
	board_hwid_settings(identity_hwid());
}

void __attribute__((noinline)) hardware_init(void)
{
	pmc_enable_periph_clk(ID_PIOA);
	pmc_enable_periph_clk(ID_PIOB);
	identity_read(); /* board_init() needs the hardware ID */
	clock_init_first();
	/* leave before any pin is driven when the image is for another board */
	if (!BOARD_ACCEPTS(identity_hwid()))
		reset_to_bootloader();

	board_init();
	regions_start();
	stored_config_start();
	config_load();
	led_drivers_start();
}
