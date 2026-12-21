/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef PINS_H
#define PINS_H

#include "common.h"

/* places in the table in pins.c */
enum {
	PIN_UART_TX = 0,
	PIN_UART_RX = 1,
	PIN_TWI_SCL = 20,
	PIN_TWI_SDA = 21,
	PIN_LED0 = 36,
	PIN_LED1 = 37,
	PIN_LED2 = 38,
	PIN_IMU = 24,
	PIN_CABLE = 25,
	PIN_RADIO = 26,
	PIN_FPGA_READY = 27,
	PIN_FPGA_DEMOD = 28,
	PIN_BUTTON = 47,
	PIN_NONE = 0xff
};

/* where the pins that aren't the processor's start */
enum {
	HW_FPGA = 0x80,
	HW_RADIO = 0xC0,
	HW_SILEGO = 0xF0
};

void pins_init(void);
void pin_setup(uint8_t i);
void pin_off(uint8_t i);
void pin_select(uint8_t i, bool peripheral);
void pin_set_dir(uint8_t i, bool output);
void pin_set_active(uint8_t i, bool active);
void pin_enable_irq(uint8_t i, void (*h)(uint8_t));
uint8_t pin_irq_setup(uint8_t i, void (*h)(uint8_t));
void pin_irq_on(uint8_t i);
void pin_irq_off(uint8_t i);
void pin_wake(uint8_t i, bool on);
void pin_hold_low(uint8_t i, bool hold);
uint8_t pin_find(const char *name);
bool pin_is_high(uint8_t i);
void pin_set_level(uint8_t i, bool high);
uint8_t pin_hw(uint8_t i);
bool pin_active_high(uint8_t i);
void pin_set_mode(uint8_t i, uint8_t mode);
bool pin_can_interrupt(uint8_t i);
void pins_fpga_setup(void);
void pins_radio_setup(bool there);
bool pin_is_set_up(uint8_t i);
bool pin_ready(uint8_t i);
bool pin_is_active(uint8_t i);
void pin_radio_report(uint8_t hw, bool high);
uint8_t pin_named(const char *s);
uint8_t pin_index(uint8_t hw);
bool pin_on_fpga(uint8_t i);

#endif
