/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef ADC_H
#define ADC_H

#include "common.h"

bool adc_read(uint8_t i, void (*f)(uint32_t));
#define ADC_BATTERY 1  /* its place in adc.c's list */
#define ADC_RADIO 0x10 /* the radio chip's channels start here */
void adc_radio_value(uint16_t channel, uint32_t v);
void adc_poll(void);
void adc_stopwatches(void);
void adc_supply(uint8_t i, uint8_t enable_pin, uint32_t settle_us);
void adc_radio_channels(void);

void adc_init_hw(void);

#endif
