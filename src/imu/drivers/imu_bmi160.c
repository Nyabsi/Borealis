/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "imu_bmi160.h"
#include "debug.h"
#include "device.h"
#include "spi.h"
#include "imu_driver.h"
#include <string.h>
#include <delay.h>
#include "FreeRTOS.h"
#include "task.h"

enum {
	CHIP_ID = 0x00,
	GYRO_DATA = 0x0C,
	FIFO_LENGTH = 0x22,
	ACC_CONF = 0x40,
	ACC_RANGE = 0x41,
	GYR_CONF = 0x42,
	GYR_RANGE = 0x43,
	INT_EN_1 = 0x51,
	INT_OUT_CTRL = 0x53,
	INT_MAP_1 = 0x56,
	PMU_TRIGGER = 0x6C,
	CMD = 0x7E,
	SPI_MODE = 0x7F
};

#define READ 0x80 /* with a register, to read it */
#define BMI160 0xD1

/* ACC_CONF and GYR_CONF */
enum {
	RATE = 0x0F,
	NORMAL_FILTER = 0x20
};

/* INT_EN_1 */
enum {
	DATA_READY = 0x10
};

/* INT_MAP_1 */
enum {
	READY_ON_INT1 = 0x80
};

/* INT_OUT_CTRL */
enum {
	INT1_ON = 0x08,
	INT1_HIGH = 0x02
};

/* ACC_RANGE */
enum {
	RANGE_2G = 3,
	RANGE_4G = 5,
	RANGE_8G = 8,
	RANGE_16G = 12
};

/* CMD */
enum {
	RESET = 0xB6,
	ACCEL_SUSPEND = 0x10,
	ACCEL_NORMAL = 0x11,
	GYRO_SUSPEND = 0x14,
	GYRO_NORMAL = 0x15
};

static uint8_t device;

static uint8_t reg_read(uint8_t reg)
{
	uint8_t out[2] = { reg | READ, 0 }, in[2] = { 0, 0 };

	if (imu_spi(device, in, out, 2))
		debug_log("IMU: SPI transfer failed\n");
	return in[1];
}

static int command(uint8_t reg, uint8_t v)
{
	uint8_t out[2] = { reg, v }, in[2];
	int r = imu_spi(device, in, out, 2);

	delay_ms(1);

	if (r)
		debug_log("IMU: SPI transfer failed\n");
	return r;
}

static int reg_write(uint8_t reg, uint8_t v)
{
	int r = command(reg, v);
	uint8_t now = reg_read(reg);
	if (now != v) {
		debug_log("IMU: invalid reg: %2x, %2x, %2x\n", reg, v, now);
		return 1;
	}

	return r;
}

static int bits_clear(uint8_t reg, uint8_t bits)
{
	return reg_write(reg, reg_read(reg) & (uint8_t)~bits);
}

static int bits_set(uint8_t reg, uint8_t bits)
{
	return reg_write(reg, reg_read(reg) | bits);
}

static uint8_t accel_bits(uint32_t g)
{
	static const struct {
		uint32_t g;
		uint8_t bits;
	} t[4] = { { 2, RANGE_2G },
	           { 4, RANGE_4G },
	           { 8, RANGE_8G },
	           { 16, RANGE_16G } };

	for (int i = 0; i < 4; i++)
		if (t[i].g == g)
			return t[i].bits;

	debug_log("IMU: invalid accel scale\n");
	return 0;
}

static uint8_t gyro_bits(uint32_t dps)
{
	static const struct {
		uint32_t dps;
		uint8_t bits;
	} t[5] = {
		{ 125, 4 }, { 250, 3 }, { 500, 2 }, { 1000, 1 }, { 2000, 0 }
	};

	for (int i = 0; i < 5; i++)
		if (t[i].dps == dps)
			return t[i].bits;

	debug_log("IMU: invalid gyro scale\n");
	return 0;
}

static int rate_set(uint32_t hz)
{
	static const struct {
		uint32_t hz;
		uint8_t bits;
	} accel[12] = { { 1, 1 },   { 2, 2 },    { 3, 3 },    { 6, 4 },
	                { 13, 5 },  { 25, 6 },   { 60, 7 },   { 100, 8 },
	                { 200, 9 }, { 400, 10 }, { 800, 11 }, { 1600, 12 } },
	  gyro[8] = { { 25, 6 },   { 50, 7 },   { 100, 8 },   { 200, 9 },
	              { 400, 10 }, { 800, 11 }, { 1600, 12 }, { 3200, 13 } };

	uint8_t a = 0, g = 0;
	int i;

	bits_clear(ACC_CONF, RATE);
	for (i = 0; i < 12; i++)
		if (accel[i].hz == hz)
			break;

	if (i < 12)
		a = accel[i].bits;
	else
		debug_log("IMU: invalid accel rate\n");

	bits_set(ACC_CONF, a | NORMAL_FILTER);
	bits_clear(GYR_CONF, RATE);

	for (i = 0; i < 8; i++)
		if (gyro[i].hz == hz)
			break;

	if (i < 8)
		g = gyro[i].bits;
	else
		debug_log("IMU: invalid gyro rate\n");

	bits_set(GYR_CONF, g | NORMAL_FILTER);
	command(CMD, ACCEL_NORMAL);
	vTaskDelay(4 + 1);
	int r = command(CMD, GYRO_NORMAL);
	vTaskDelay(4 + 1);

	return r;
}

static int configure(struct imu_settings *s)
{
	/* 2000, 1000, 500, 250, 125 degrees/s */
	static const uint8_t gyro_code[5] = { 3, 2, 1, 0, 4 };
	reg_write(ACC_RANGE, accel_bits(s->accel));
	reg_write(GYR_RANGE, gyro_bits(s->gyro));
	rate_set(s->rate);
	uint8_t g = gyro_bits(s->gyro), a = accel_bits(s->accel);
	s->gyro_code = g < 5 ? gyro_code[g] : 0;
	s->accel_code = a == RANGE_4G  ? 1 :
	                a == RANGE_8G  ? 2 :
	                a == RANGE_16G ? 3 :
	                                 0;

	return 0;
}

static int init(struct imu_settings *s)
{
	device = spi_find("imu_bmi160");
	if (device == SPI_NONE) {
		debug_log("[imu] no bmi160\n");
		return 1;
	}

	reg_read(SPI_MODE); /* the first read switches the sensor to SPI */
	uint8_t id = reg_read(CHIP_ID);
	if (id != BMI160) {
		debug_log("[imu] invalid id - 0x%x\n", id);
		return 1;
	}

	return configure(s);
}

static int sample_read(struct imu_sample *s)
{
	uint8_t out[13] = { GYRO_DATA | READ }, in[13] = { 0 };
	int r = imu_spi(device, in, out, 13);
	if (r)
		debug_log("IMU: SPI transfer failed\n");

	memcpy(s->gyro, in + 1, 6);
	memcpy(s->accel, in + 7, 6);

	return r;
}

static int irq_on(void) /* "data ready" on the INT1 pin */
{
	reg_write(INT_MAP_1, READY_ON_INT1);
	reg_write(INT_EN_1, DATA_READY);
	reg_write(INT_OUT_CTRL, INT1_ON | INT1_HIGH);

	return 0;
}

static int start(void)
{
	struct imu_sample s;

	sample_read(&s);

	return irq_on();
}

static int clear(void)
{
	struct imu_sample s;
	return sample_read(&s);
}

static int stop(void)
{
	return reg_write(INT_OUT_CTRL, 0);
}

static int wom_off(void)
{
	return reg_write(PMU_TRIGGER, 0);
}

static int wom_on(uint32_t threshold, float rate)
{
	(void)threshold;
	(void)rate;

	return reg_write(PMU_TRIGGER, 0x10);
}

static int one(void)
{
	return 1;
}

static int sleep_set(bool on)
{
	command(CMD, on ? ACCEL_SUSPEND : ACCEL_NORMAL);
	vTaskDelay(4 + 1);
	int r = command(CMD, on ? GYRO_SUSPEND : GYRO_NORMAL);
	vTaskDelay(4 + 1);

	return r;
}

static int reset(void)
{
	reg_read(SPI_MODE);
	int r = command(CMD, RESET);
	vTaskDelay(100 + 1);
	reg_read(SPI_MODE);

	return r;
}

static int fifo_overflowed(void)
{
	uint32_t low = reg_read(FIFO_LENGTH);
	return (reg_read(FIFO_LENGTH + 1) | low) >= 0x400;
}

static int fifo_empty(void)
{
	uint32_t low = reg_read(FIFO_LENGTH);
	return (reg_read(FIFO_LENGTH + 1) | low) == 0;
}

const struct imu_driver imu_bmi160 = {
	"bmi160",    init,    start,  clear,           irq_on,
	stop,        wom_off, wom_on, configure,       sleep_set,
	reset,       one,     one,    fifo_overflowed, fifo_empty,
	sample_read,
};
