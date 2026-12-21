/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "i2c.h"
#include "board_def.h"
#include "debug.h"
#include "fault.h"
#include "pins.h"
#include <flexcom.h>
#include <delay.h>
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include <string.h>

static SemaphoreHandle_t lock, done;
static uint8_t *cur, *end;
static bool reading;
/* 0 idle, 2 waiting for the bus to finish, anything else moving data */
static volatile uint8_t state;
static volatile int result; /* 1 worked, 2 refused */
/* the speed the bus is set to now */
static uint32_t bus_hz = 400000;

void i2c_controller_init(void)
{
	BOARD_TWI->TWI_IDR = 0xFFFFFFFF;
	(void)BOARD_TWI->TWI_SR;
	BOARD_TWI->TWI_CR = TWI_CR_SWRST;
	(void)BOARD_TWI->TWI_RHR;
	BOARD_TWI->TWI_CR = TWI_CR_MSDIS;
	BOARD_TWI->TWI_CR = TWI_CR_SVDIS;
	BOARD_TWI->TWI_CR = TWI_CR_MSEN;
	/* 400 kHz */
	BOARD_TWI->TWI_CWGR = TWI_CWGR_CLDIV(145) | TWI_CWGR_CHDIV(145);
}

static void irq_off(uint32_t flags)
{
	BOARD_TWI->TWI_IDR = flags;
	(void)BOARD_TWI->TWI_SR;
}

static int step(void)
{
	if (state == 0)
		return -1;

	uint32_t sr = BOARD_TWI->TWI_SR;

	if (sr & (TWI_SR_NACK | TWI_SR_ARBLST)) {
		irq_off(TWI_IDR_NACK | TWI_IDR_TXRDY | TWI_IDR_RXRDY |
		        TWI_IDR_TXCOMP);
		state = 0;
		return 2;
	}

	if (state == 2 && (sr & TWI_SR_TXCOMP)) {
		state = 0;
		irq_off(TWI_IDR_TXCOMP);
		return 1;
	}

	if (reading) {
		*cur++ = BOARD_TWI->TWI_RHR;
		if (cur == end - 1) {
			BOARD_TWI->TWI_CR = TWI_CR_STOP;
			return 0;
		}

		if (cur != end)
			return 0;

		irq_off(TWI_IDR_NACK | TWI_IDR_RXRDY);
	} else {
		if (cur != end) {
			BOARD_TWI->TWI_THR = *cur++;
			return 0;
		}

		irq_off(TWI_IDR_NACK | TWI_IDR_TXRDY);
		BOARD_TWI->TWI_CR = TWI_CR_STOP;
	}

	state = 2;
	BOARD_TWI->TWI_IER = TWI_IER_TXCOMP;

	return 0;
}

void BOARD_TWI_Handler(void)
{
	BaseType_t wake = pdFALSE;
	int r = step();
	if (r == 1 || r == 2) {
		result = r;
		xSemaphoreGiveFromISR(done, &wake);
	}

	portYIELD_FROM_ISR(wake);
}

static bool finish(void)
{
	bool ok = xSemaphoreTake(done, 200) == pdTRUE && result == 1;
	if (!ok) {
		taskENTER_CRITICAL();
		irq_off(0xFFFFFFFF);
		xSemaphoreTake(done, 0);
		i2c_controller_init();
		bus_hz = 400000;
		state = 0;
		taskEXIT_CRITICAL();
	}

	FAIL_IF(xSemaphoreGive(lock) != pdTRUE);
	return ok;
}

static bool begin(uint8_t addr, uint8_t reg, uint8_t *data, uint32_t n,
                  bool read)
{
	FAIL_IF(__get_IPSR()); /* it waits, so never from an interrupt */
	if (xSemaphoreTake(lock, portMAX_DELAY) != pdTRUE)
		return false;

	result = -1;
	state = read ? 3 : 1;
	reading = read;
	BOARD_TWI->TWI_MMR = 0;
	BOARD_TWI->TWI_MMR = TWI_MMR_DADR(addr) | TWI_MMR_IADRSZ_1_BYTE |
	                     (read ? TWI_MMR_MREAD : 0);
	BOARD_TWI->TWI_IADR = 0;
	BOARD_TWI->TWI_IADR = reg;
	cur = data;
	end = data + n;

	return true;
}

bool i2c_read(uint8_t addr, uint8_t reg, uint8_t *value)
{
	static uint8_t buf[1];
	if (!begin(addr, reg, buf, 1, true))
		return false;

	(void)BOARD_TWI->TWI_RHR;
	BOARD_TWI->TWI_CR = TWI_CR_START | TWI_CR_STOP;
	BOARD_TWI->TWI_IER = TWI_IER_NACK | TWI_IER_RXRDY;

	if (!finish())
		return false;

	*value = buf[0];
	return true;
}

bool i2c_write(uint8_t addr, uint8_t reg, uint8_t value)
{
	static uint8_t buf[1];
	if (!begin(addr, reg, buf, 1, false))
		return false;

	buf[0] = value;
	BOARD_TWI->TWI_THR = *cur++;
	BOARD_TWI->TWI_IER = TWI_IER_NACK | TWI_IER_TXRDY;

	return finish();
}

void i2c_start(void)
{
	static StaticSemaphore_t a, b;

	lock = xSemaphoreCreateMutexStatic(&a);
	FAIL_IF(!lock);
	done = xSemaphoreCreateBinaryStatic(&b);
	FAIL_IF(!done);
}

/* 0 worked, 8 no answer, 0x0D timed out */
static const struct {
	uint32_t hz;
	uint8_t addr;
	const char *name;
} devices[] = { BOARD_I2C_DEVICES };

#define DEVICES (sizeof devices / sizeof *devices)

uint8_t i2c_device(const char *name)
{
	for (uint8_t i = 0; i < DEVICES; i++)
		if (!strcmp(devices[i].name, name))
			return i;
	return 0xFF;
}

uint8_t i2c_address(uint8_t dev)
{
	FAIL_IF(dev >= DEVICES);
	return devices[dev].addr;
}

__attribute__((noinline)) uint32_t i2c_speed_code(uint32_t hz)
{
	uint32_t div = 0x7270000u / (hz * 2) - 4, shift = 0;
	while (div > 0xFF && shift < 7) {
		div >>= 1;
		shift++;
	}

	return (div & 0xFF) | ((div << 8) & 0xFFFF) | ((shift << 16) & 0x70000);
}

static void speed(uint32_t hz)
{
	bus_hz = hz;
	BOARD_TWI->TWI_IDR = 0xFFFFFFFF;
	(void)BOARD_TWI->TWI_SR;
	BOARD_TWI->TWI_CR = TWI_CR_SWRST;
	(void)BOARD_TWI->TWI_RHR;
	BOARD_TWI->TWI_CR = TWI_CR_MSDIS;
	BOARD_TWI->TWI_CR = TWI_CR_SVDIS;
	BOARD_TWI->TWI_CR = TWI_CR_MSEN;
	BOARD_TWI->TWI_CWGR = i2c_speed_code(hz);
}

static uint8_t dev_begin(uint8_t dev, uint8_t reg, uint8_t *data, uint32_t n,
                         bool read)
{
	FAIL_IF(dev >= DEVICES);
	FAIL_IF(__get_IPSR());

	if (xSemaphoreTake(lock, portMAX_DELAY) != pdTRUE)
		return 0x0D;
	if (devices[dev].hz != bus_hz)
		speed(devices[dev].hz);

	result = -1;
	state = read ? 3 : 1;
	reading = read;
	BOARD_TWI->TWI_MMR = 0;
	BOARD_TWI->TWI_MMR = TWI_MMR_DADR(devices[dev].addr) |
	                     TWI_MMR_IADRSZ_1_BYTE | (read ? TWI_MMR_MREAD : 0);
	BOARD_TWI->TWI_IADR = 0;
	BOARD_TWI->TWI_IADR = reg;
	cur = data;
	end = data + n;

	return 0;
}

static uint8_t dev_finish(void)
{
	if (finish())
		return 0;
	return result == 2 ? 8 : 0x0D;
}

uint8_t i2c_dev_read(uint8_t dev, uint8_t reg, void *to, uint32_t n)
{
	uint8_t r = dev_begin(dev, reg, to, n, true);
	if (r)
		return r;

	(void)BOARD_TWI->TWI_RHR;
	BOARD_TWI->TWI_CR = n == 1 ? TWI_CR_START | TWI_CR_STOP : TWI_CR_START;
	BOARD_TWI->TWI_IER = TWI_IER_NACK | TWI_IER_RXRDY;
	r = dev_finish();
	if (r)
		debug_log(
			"[twi] twi_manager_read Failed PID: %02x [dv %02x] to _twi_wait_for_transfer_complete\n",
			dev, devices[dev].addr);
	return r;
}

uint8_t i2c_dev_write(uint8_t dev, uint8_t reg, const void *from, uint32_t n)
{
	uint8_t r = dev_begin(dev, reg, (uint8_t *)(uintptr_t)from, n, false);
	if (r)
		return r;

	BOARD_TWI->TWI_THR = *cur++;
	BOARD_TWI->TWI_IER = TWI_IER_NACK | TWI_IER_TXRDY;

	return dev_finish();
}

bool i2c_probe(uint8_t addr)
{
	static uint8_t buf[1];

	FAIL_IF(__get_IPSR());

	if (xSemaphoreTake(lock, portMAX_DELAY) != pdTRUE)
		return false;

	result = -1;
	state = 1;
	reading = false;
	BOARD_TWI->TWI_MMR = 0;
	BOARD_TWI->TWI_MMR = TWI_MMR_DADR(addr);
	BOARD_TWI->TWI_IADR = 0;
	BOARD_TWI->TWI_IADR = 0;
	buf[0] = 0;
	cur = buf;
	end = buf + 1;
	BOARD_TWI->TWI_THR = *cur++;
	BOARD_TWI->TWI_IER = TWI_IER_NACK | TWI_IER_TXRDY;

	return finish();
}

void i2c_init(void)
{
	i2c_start();
	NVIC_DisableIRQ(BOARD_TWI_IRQn);
	flexcom_enable(BOARD_TWI_FLEXCOM);
	flexcom_set_opmode(BOARD_TWI_FLEXCOM, FLEXCOM_TWI);

	pin_select(PIN_TWI_SCL, false);
	pin_select(PIN_TWI_SDA, false);
	pin_set_active(PIN_TWI_SCL, false);
	pin_set_active(PIN_TWI_SDA, false);
	pin_set_dir(PIN_TWI_SCL, false);
	pin_set_dir(PIN_TWI_SDA, false);

	for (int n = 0; n < 32; n++) {
		pin_set_dir(PIN_TWI_SCL, true);
		delay_us(1);
		pin_set_dir(PIN_TWI_SCL, false);
		delay_us(1);
	}

	pin_select(PIN_TWI_SCL, true);
	pin_select(PIN_TWI_SDA, true);

	BOARD_TWI->TWI_IDR = 0xFFFFFFFF;
	(void)BOARD_TWI->TWI_SR;
	i2c_controller_init();
	debug_log("[twi] %s\n", "twi2");

	NVIC_ClearPendingIRQ(BOARD_TWI_IRQn);
	NVIC_SetPriority(BOARD_TWI_IRQn, 9);
	NVIC_EnableIRQ(BOARD_TWI_IRQn);
}
