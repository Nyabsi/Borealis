/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef HAPTICS_GPIO_H
#define HAPTICS_GPIO_H

#include "common.h"

int haptics_gpio_pulse(uint32_t us, uint32_t count, uint32_t between_us,
                       uint16_t priority);
bool haptics_gpio_idle(void);
int haptics_gpio_shutdown(void);

#endif
