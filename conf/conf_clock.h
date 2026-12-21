/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef CONF_CLOCK_H
#define CONF_CLOCK_H
/* Only lets the Atmel headers compile. The real clock setup is src/clock.c. */
#define CONFIG_SYSCLK_SOURCE  SYSCLK_SRC_PLLACK
#define CONFIG_SYSCLK_PRES    SYSCLK_PRES_1
#define CONFIG_PLL0_SOURCE    PLL_SRC_SLCK_XTAL
#define CONFIG_PLL0_MUL       3662
#define CONFIG_PLL0_DIV       1

#define CONFIG_PLL1_SOURCE    PLL_SRC_SLCK_XTAL
#define CONFIG_PLL1_MUL       1465
#define CONFIG_PLL1_DIV       1
#define CONFIG_USBCLK_SOURCE  USBCLK_SRC_PLL1
#define CONFIG_USBCLK_DIV     1
#endif
