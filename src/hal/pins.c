/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "pins.h"
#include "battery_ti.h"
#include "board_def.h"
#include "buttons.h"
#include "debug.h"
#include "fault.h"
#include "fpga_pins.h"
#include "imu.h"
#include "radio.h"
#include "radio_pins.h"
#include "usb_manager.h"
#include "msg_router.h"
#include <pmc.h>
#include <string.h>
#include <strings.h>
#include "pins_types.h"

/* mode */
#define MUX_B 0x01
#define PULLUP 0x08
#define PULLDOWN 0x10
#define OPEN_DRAIN 0x20
#define GLITCH 0x40
#define DEBOUNCE 0x80
/* flags */
#define PERIPH 0x01
#define OUTPUT 0x02
#define ACT_HIGH 0x04
#define ACTIVE 0x08 /* start in the active state */
/* usable; the FPGA's and the radio chip's pins only once those are up */
#define READY 0x10
#define SET_UP 0x20

#define PA(n) (n)
#define PB(n) (32 + (n))
#define VIRT(n) (n) /* on the FPGA or the radio chip */
#define NONE 0xFF   /* a place this board has no pin for */

static struct pin pins[] = { BOARD_PINS };

static bool on_mcu(uint8_t i)
{
	return pins[i].hw <= 0x2F;
}

static Pio *port(uint8_t i)
{
	return pins[i].hw < 32 ? PIOA : PIOB;
}

static uint32_t mask(uint8_t i)
{
	return 1u << (pins[i].hw & 31);
}

static void write_dir(uint8_t i, bool output)
{
	if (output)
		port(i)->PIO_OER = mask(i);
	else
		port(i)->PIO_ODR = mask(i);

	port(i)->PIO_OWER = mask(i);
}

static void write_mode(uint8_t i)
{
	Pio *p = port(i);
	uint32_t m = mask(i);
	uint8_t mode = pins[i].mode;
	if (mode & PULLUP)
		p->PIO_PUER = m;
	else
		p->PIO_PUDR = m;
	if (mode & PULLDOWN)
		p->PIO_PPDER = m;
	else
		p->PIO_PPDDR = m;
	if (mode & OPEN_DRAIN)
		p->PIO_MDER = m;
	else
		p->PIO_MDDR = m;
	if (mode & (GLITCH | DEBOUNCE))
		p->PIO_IFER = m;
	else
		p->PIO_IFDR = m;
	if (mode & DEBOUNCE)
		p->PIO_IFSCER = m;
	else
		p->PIO_IFSCDR = m;

	uint32_t r = p->PIO_ABCDSR[0];
	p->PIO_ABCDSR[0] = (mode & 1) ? r | m : r & ~m;
	r = p->PIO_ABCDSR[1];
	p->PIO_ABCDSR[1] = (mode & 2) ? r | m : r & ~m;
}

#define COUNT (sizeof pins / sizeof *pins)

/* from kind() */
enum {
	ON_MCU = 0,
	ON_FPGA = 1,
	ON_RADIO = 3,
	ON_SILEGO = 4
};

/* when a pin interrupts */
enum {
	CHANGES = 0,
	FALLS = 1,
	RISES = 2,
	IS_LOW = 3,
	IS_HIGH = 4
};

static uint8_t kind(uint8_t i)
{
	uint8_t hw = pins[i].hw;
	return hw <= 0x2F                       ? ON_MCU :
	       (uint8_t)(hw - HW_FPGA) <= 0x0E  ? ON_FPGA :
	       (uint8_t)(hw - 0xA0) <= 0x12     ? 2 :
	       (uint8_t)(hw - HW_RADIO) <= 0x1F ? ON_RADIO :
	       (uint8_t)(hw - HW_SILEGO) <= 5   ? ON_SILEGO :
	                                          6;
}

static const struct {
	uint8_t pin, how;
	uint8_t wakes; /* from sleep */
} irq_pins[] = { BOARD_IRQ_PINS };

#define IRQS (sizeof irq_pins / sizeof *irq_pins)

_Static_assert(IRQS <= 16, "too many interrupt pins");

static void (*irq_handler[IRQS])(uint8_t);
/* one bit for each that is on */
static volatile uint16_t irq_enabled;

static uint8_t irq_index(uint8_t i)
{
	FAIL_IF(i >= COUNT);
	for (uint8_t k = 0; k < IRQS; k++)
		if (irq_pins[k].pin == i)
			return k;
	return 0xFF;
}

static bool interrupts(uint8_t i)
{
	return irq_index(i) < IRQS;
}

static uint16_t fpga_bit(uint8_t i)
{
	FAIL_IF(i >= COUNT);
	FAIL_IF(kind(i) != ON_FPGA);

	return (uint16_t)(1u << (pins[i].hw - 0x81));
}

static void set_level(uint8_t i, bool high)
{
	FAIL_IF(i >= COUNT);
	switch (kind(i)) {
	case ON_MCU:
		if (!(pins[i].flags & OUTPUT))
			break;
		if (high)
			port(i)->PIO_SODR = mask(i);
		else
			port(i)->PIO_CODR = mask(i);
		return;
	case ON_FPGA:
		if (fpga_pins_ready() && fpga_pin_level(fpga_bit(i), high))
			return;
		break;
	case ON_RADIO:
		radio_pin(RP_LEVEL, pins[i].hw - HW_RADIO, high);
		return;
	}

	debug_log("PIN: Error setting pin %i level\n", i);
}

void pin_set_active(uint8_t i, bool active)
{
	if (i >= COUNT)
		ASSERT_FAILED();
	if (!(pins[i].flags & OUTPUT))
		return;

	set_level(i, active == !!(pins[i].flags & ACT_HIGH));
}

static void apply_mode(uint8_t i)
{
	FAIL_IF(i >= COUNT);
	uint8_t k = kind(i), mode = pins[i].mode;
	if (k == ON_MCU) {
		Pio *p = port(i);

		if (pins[i].flags & PERIPH) {
			p->PIO_PDR = mask(i);
			write_mode(i);
			return;
		}

		write_mode(i);
		p->PIO_PER = mask(i);

		if (mode & DEBOUNCE) {
			p->PIO_IFSCER = mask(i);
			p->PIO_SCDR = 32768 / (2 * 163) - 1;
		}
	} else if (k == ON_RADIO)
		radio_pin(RP_PULL, pins[i].hw - HW_RADIO,
		          mode & PULLDOWN ? 2 :
		          mode & PULLUP   ? 1 :
		                            0); /* its pull */
	else if (k != ON_FPGA) {
		debug_log("Error setting pin mode\n");
		return;
	}

	pin_set_active(i, pins[i].flags & ACTIVE);
}

void pin_set_dir(uint8_t i, bool output)
{
	FAIL_IF(i >= COUNT);
	switch (kind(i)) {
	case ON_MCU:
		write_dir(i, output);
		break;
	case ON_FPGA:
		if (!fpga_pins_ready() ||
		    !fpga_pin_dir(fpga_bit(i), pins[i].flags & OUTPUT))
			debug_log("PIN: Error setting pin %i direction\n", i);
		break;
	case ON_RADIO:
		radio_pin(RP_DIRECTION, pins[i].hw - HW_RADIO, output ? 1 : 2);
		break;
	default:
		debug_log("PIN: Error setting pin %i direction\n", i);
	}

	pins[i].flags = (pins[i].flags & ~OUTPUT) | (output ? OUTPUT : 0);
}

void pin_setup(uint8_t i)
{
	if (i == PIN_NONE)
		return;

	FAIL_IF(i >= COUNT);
	pin_set_dir(i, pins[i].flags & OUTPUT);
	apply_mode(i);
}

void pin_off(uint8_t i)
{
	if (i == PIN_NONE || !on_mcu(i))
		return;

	write_dir(i, false);
	apply_mode(i);
}

void pin_hold_low(uint8_t i, bool hold)
{
	if (hold) {
		apply_mode(i);
		write_dir(i, true);
	} else {
		write_dir(i, false);
		pin_setup(i);
	}
}

void pin_select(uint8_t i, bool peripheral)
{
	if (i >= COUNT) {
		debug_log("PIN: Invalid pin %i\n", i);
		return;
	}

	if (!on_mcu(i)) {
		FAIL_IF(pins[i].flags & PERIPH);
		return;
	}

	pins[i].flags = (pins[i].flags & ~PERIPH) | (peripheral ? PERIPH : 0);
	if (peripheral)
		port(i)->PIO_PDR = mask(i);
	else
		port(i)->PIO_PER = mask(i);
}

static uint8_t port_number(uint8_t i)
{
	FAIL_IF(i >= COUNT);
	FAIL_IF(!on_mcu(i));

	return pins[i].hw >> 5;
}

static Pio *port_of(uint8_t i)
{
	return (Pio *)(0x400E0E00u + ((uint32_t)port_number(i) << 9));
}

static uint32_t port_id(uint8_t i)
{
	FAIL_IF(i >= COUNT);
	FAIL_IF(!on_mcu(i));
	uint8_t n = port_number(i);
	if (n == 0)
		return ID_PIOA;

	FAIL_IF(n != 1);
	return ID_PIOB;
}

static uint32_t port_mask(uint8_t i)
{
	FAIL_IF(i >= COUNT);
	FAIL_IF(!on_mcu(i));

	return 1u << (pins[i].hw & 31);
}

static struct {
	uint32_t id, mask, attr;
	void (*handler)(uint32_t, uint32_t);
} sources[20];

static uint32_t source_count;

static void pio_configure_interrupt(Pio *p, uint32_t m, uint32_t attr)
{
	if (!(attr & 0x10)) {
		p->PIO_AIMDR = m;
		return;
	}

	p->PIO_AIMER = m;
	if (attr & 0x20)
		p->PIO_REHLSR = m;
	else
		p->PIO_FELLSR = m;
	if (attr & 0x40)
		p->PIO_ESR = m;
	else
		p->PIO_LSR = m;
}

static __attribute__((minsize, noinline)) uint32_t
pio_handler_set(Pio *p, uint32_t id, uint32_t m, uint32_t attr,
                void (*h)(uint32_t, uint32_t))
{
	for (uint32_t k = 0; k < source_count; k++)
		if (sources[k].id == id && sources[k].mask == m &&
		    sources[k].attr == attr && sources[k].handler == h)
			return 0;
	if (source_count >= 20)
		return 1;

	sources[source_count].handler = h;
	sources[source_count].id = id;
	sources[source_count].mask = m;
	sources[source_count].attr = attr;
	source_count++;
	pio_configure_interrupt(p, m, attr);

	return 0;
}

static uint32_t pio_handler_set_pin(uint8_t hw, uint32_t attr,
                                    void (*h)(uint32_t, uint32_t))
{
	return pio_handler_set(
		(Pio *)(0x400E0E00u + ((uint32_t)(hw >> 5) << 9)),
		ID_PIOA + (hw >> 5), 1u << (hw & 31), attr, h);
}

static void pio_handler_process(Pio *p, uint32_t id)
{
	uint32_t isr = p->PIO_ISR; /* reading it clears it */
	uint32_t st = p->PIO_IMR & isr;
	if (!st)
		return;
	for (uint32_t k = 0;;) {
		if (sources[k].id == id && (sources[k].mask & st)) {
			sources[k].handler(id, sources[k].mask);
			st &= ~sources[k].mask;
		}

		if (++k >= 20 || !st)
			break;
	}
}

static void pin_dispatch(uint32_t id, uint32_t m)
{
	for (uint8_t i = 0; i < COUNT; i++) {
		if (!on_mcu(i))
			continue;

		uint32_t a = port_id(i), b = port_mask(i);
		if (a != id || b != m)
			continue;

		uint8_t k = irq_index(i);
		FAIL_IF(k >= IRQS);

		if (irq_handler[k])
			irq_handler[k](i);
		return;
	}
}

void PIOA_Handler(void)
{
	pio_handler_process(PIOA, ID_PIOA);
}

void PIOB_Handler(void)
{
	pio_handler_process(PIOB, ID_PIOB);
}

static __attribute__((minsize, noinline)) uint32_t wake_input(uint8_t hw,
                                                              uint8_t how,
                                                              bool on)
{
	static const struct {
		uint32_t hw, bit;
	} t[16] = {
		{ 0, 1 },         { 1, 2 },         { 2, 4 },
		{ 3, 0x200 },     { 4, 0x400 },     { 5, 0x10 },
		{ 8, 0x20 },      { 9, 0x40 },      { 0xE, 0x100 },
		{ 0x10, 0x80 },   { 0x17, 8 },      { 0x18, 0x800 },
		{ 0x22, 0x1000 }, { 0x23, 0x2000 }, { 0x28, 0x4000 },
		{ 0x29, 0x8000 },
	};

	unsigned k = 0;
	while (k < 16 && t[k].hw != hw)
		k++;
	if (k == 16)
		return 3;
	if (!on) {
		PMC->PMC_FSMR &= ~(t[k].bit & 0x7FFFF);
		return 0;
	}

	PMC->PMC_FSMR |= t[k].bit & 0x7FFFF;
	if (how == RISES)
		PMC->PMC_FSPR |= t[k].bit;
	else
		PMC->PMC_FSPR &= ~t[k].bit;
	return 0;
}

__attribute__((minsize, noinline)) uint8_t pin_irq_setup(uint8_t i,
                                                         void (*h)(uint8_t))
{
	if (i >= COUNT) {
		debug_log("PIN: Invalid pin %i\n", i);
		return 0;
	}

	FAIL_IF(kind(i) == ON_FPGA);
	uint8_t k = irq_index(i);
	FAIL_IF(k >= IRQS);
	irq_handler[k] = h;

	if (!on_mcu(i))
		return 1;

	(void)port_number(i);
	(void)port_of(i);
	(void)port_id(i);
	FAIL_IF(pio_handler_set_pin(pins[i].hw, irq_pins[k].how, pin_dispatch));
	Pio *p = port(i);
	uint32_t m = mask(i);

	switch (irq_pins[k].how) {
	case FALLS:
		p->PIO_ESR = m;
		p->PIO_FELLSR = m;
		p->PIO_AIMER = m;
		break;
	case RISES:
		p->PIO_ESR = m;
		p->PIO_REHLSR = m;
		p->PIO_AIMER = m;
		break;
	case IS_LOW:
		p->PIO_LSR = m;
		p->PIO_FELLSR = m;
		p->PIO_AIMER = m;
		break;
	case IS_HIGH:
		p->PIO_LSR = m;
		p->PIO_REHLSR = m;
		p->PIO_AIMER = m;
		break;
	default:
		p->PIO_AIMDR = m;
		break;
	}

	write_mode(i);
	p->PIO_PER = m;

	return 1;
}

void pin_irq_on(uint8_t i)
{
	FAIL_IF(i >= COUNT);
	FAIL_IF(kind(i) == ON_FPGA);
	uint8_t k = irq_index(i);
	FAIL_IF(k >= IRQS);
	irq_enabled |= (uint16_t)(1u << k);

	if (!on_mcu(i))
		return;

	port(i)->PIO_IER = mask(i);
	FAIL_IF(irq_pins[k].wakes &&
	        wake_input(pins[i].hw, irq_pins[k].how, true));
	NVIC_EnableIRQ(port_id(i) == ID_PIOA ? PIOA_IRQn : PIOB_IRQn);
}

void pin_irq_off(uint8_t i)
{
	FAIL_IF(i >= COUNT);
	FAIL_IF(kind(i) == ON_FPGA);
	uint8_t k = irq_index(i);
	FAIL_IF(k >= IRQS);
	irq_enabled &= (uint16_t)~(1u << k);

	if (on_mcu(i))
		port(i)->PIO_IDR = mask(i);
}

void pin_wake(uint8_t i, bool on)
{
	FAIL_IF(i >= COUNT);
	FAIL_IF(!on_mcu(i));
	uint8_t k = irq_index(i);
	FAIL_IF(k >= IRQS);
	wake_input(pins[i].hw, irq_pins[k].how, on);
}

void pin_enable_irq(uint8_t i, void (*h)(uint8_t))
{
	pin_irq_setup(i, h);
	pin_irq_on(i);
}

uint8_t pin_named(const char *s)
{
	static const struct {
		const char *word;
		uint8_t length, first;
	} kinds[] = { { "fpga", 4, HW_FPGA },
	              { "pa", 2, 0 },
	              { "pb", 2, 0x20 },
	              { "radio", 5, HW_RADIO },
	              { "slg", 3, HW_SILEGO } };

	int k = -1;
	unsigned n = 0;

	for (unsigned i = 0; i < sizeof kinds / sizeof *kinds; i++)
		if (!strncasecmp(s, kinds[i].word, kinds[i].length))
			k = (int)i;
	if (k < 0) {
		if (*s)
			debug_log("Unknown pin \"%s\"\n", s);
		return 0xFF;
	}

	s += kinds[k].length;
	while (*s == ' ')
		s++;

	for (; *s >= '0' && *s <= '9'; s++)
		n = n * 10 + (unsigned)(*s - '0');
	return (uint8_t)(kinds[k].first + n);
}

uint8_t pin_index(uint8_t hw)
{
	if (hw == NONE)
		return PIN_NONE;
	for (uint8_t i = 0; i < COUNT; i++)
		if (pins[i].hw == hw)
			return i;
	return PIN_NONE;
}

uint8_t pin_find(const char *s)
{
	return pin_index(pin_named(s));
}

bool pin_on_fpga(uint8_t i)
{
	FAIL_IF(i >= COUNT);
	return kind(i) == ON_FPGA;
}

/* the radio chip's pins, as it last reported them */
static uint8_t radio_level[(COUNT + 7) / 8];

void pin_radio_report(uint8_t hw, bool high)
{
	for (uint8_t i = 0; i < COUNT; i++) {
		if (pins[i].hw != hw)
			continue;
		if (high)
			radio_level[i >> 3] |= (uint8_t)(1u << (i & 7));
		else
			radio_level[i >> 3] &= (uint8_t)~(1u << (i & 7));
		if (!(pins[i].flags & READY)) {
			pins[i].flags |= READY;
			return;
		}

		uint8_t k = irq_index(i);
		if (k >= IRQS)
			debug_log("Pin: Errant IRQ: Pin ID #%i\n", i);
		else if ((irq_enabled >> k & 1) && irq_handler[k])
			irq_handler[k](i);
		return;
	}
}

bool pin_is_high(uint8_t i)
{
	FAIL_IF(i >= COUNT);
	switch (kind(i)) {
	case ON_MCU:
		return port(i)->PIO_PDSR & mask(i);
	case ON_FPGA:
		return fpga_pins_ready() && fpga_pin_read(fpga_bit(i));
	case ON_RADIO:
		return radio_level[i >> 3] >> (i & 7) & 1;
	}

	debug_log("Error getting pin level\n");
	return false;
}

void pin_set_level(uint8_t i, bool high)
{
	if (!(pins[i].flags & OUTPUT))
		return;

	set_level(i, high);
}

void pins_init(void)
{
	FAIL_IF(COUNT > 0x52);
	FAIL_IF(IRQS > 0xE);
	NVIC_SetPriority(PIOA_IRQn, 8);
	NVIC_SetPriority(PIOB_IRQn, 8);
	pmc_enable_periph_clk(ID_PIOA);
	pmc_enable_periph_clk(ID_PIOB);

	for (uint8_t i = 0; i < sizeof pins / sizeof *pins; i++) {
		if (on_mcu(i)) {
			pin_setup(i);
			pins[i].flags |= READY | SET_UP;
		} else
			pins[i].flags &= (uint8_t)~READY;
	}
}

void pins_fpga_setup(void)
{
	for (uint8_t i = 0; i < COUNT; i++)
		if (kind(i) == ON_FPGA) {
			pin_setup(i);
			pins[i].flags |= READY | SET_UP;
		}
}

void pins_radio_setup(bool there)
{
	for (uint8_t i = 0; i < COUNT; i++) {
		if (kind(i) != ON_RADIO)
			continue;

		pins[i].flags &= (uint8_t)~READY;
		if (!there)
			continue;

		pin_setup(i);
		if (pins[i].flags & OUTPUT)
			pins[i].flags |= READY;
		else if (!interrupts(i))
			ASSERT_FAILED();
		else {
			static const uint8_t sense[] = { 3, 1, 2, 1, 2 };

			radio_pin_sense(pins[i].hw - HW_RADIO,
			                sense[irq_pins[irq_index(i)].how],
			                true);
			pins[i].flags |= SET_UP;
		}
	}
}

bool pin_is_set_up(uint8_t i)
{
	FAIL_IF(i >= COUNT);
	return pins[i].flags & SET_UP;
}

bool pin_ready(uint8_t i)
{
	FAIL_IF(i >= COUNT);
	return pins[i].flags & READY;
}

bool pin_is_active(uint8_t i)
{
	FAIL_IF(i >= COUNT);
	return pin_is_high(i) == !!(pins[i].flags & ACT_HIGH);
}

bool pin_active_high(uint8_t i)
{
	FAIL_IF(i >= COUNT);
	return (pins[i].flags & ACT_HIGH) != 0;
}

uint8_t pin_hw(uint8_t i)
{
	FAIL_IF(i >= COUNT);
	return pins[i].hw;
}

void pin_set_mode(uint8_t i, uint8_t mode)
{
	apply_mode(i);
	pins[i].mode = mode;
}

bool pin_can_interrupt(uint8_t i)
{
	FAIL_IF(i >= COUNT);
	return interrupts(i);
}
