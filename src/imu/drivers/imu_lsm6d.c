/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "imu_lsm6d.h"
#include "debug.h"
#include "device.h"
#include "spi.h"
#include "imu_driver.h"
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"

enum {
	INT1_CTRL = 0x0D,
	WHO_AM_I = 0x0F,
	CTRL1_XL = 0x10,
	CTRL2_G = 0x11,
	CTRL3_C = 0x12,
	CTRL4_C = 0x13,
	STATUS = 0x1E,
	OUT_TEMP = 0x20,
	FIFO_STATUS2 = 0x3B
};

#define READ 0x80 /* with a register, to read it */
#define LSM6DS3 0x69
#define LSM6DSR 0x6B

/* CTRL1_XL and CTRL2_G */
enum {
	RATE = 0xF0,
	ACCEL_RANGE = 0x0C,
	GYRO_RANGE = 0x0E
};

/* CTRL3_C */
enum {
	RESET = 0x01
};

/* CTRL4_C */
enum {
	SPI_ONLY = 0x04,
	SLEEP = 0x40
};

/* INT1_CTRL */
enum {
	ACCEL_READY = 0x01
};

/* ACCEL_RANGE */
enum {
	RANGE_2G = 0,
	RANGE_16G = 4,
	RANGE_4G = 8,
	RANGE_8G = 12
};

/* GYRO_RANGE */
enum {
	RANGE_250 = 0,
	RANGE_500 = 4,
	RANGE_1000 = 8,
	RANGE_2000 = 12
};

static uint8_t device;

static uint8_t reg_read(uint8_t reg)
{
	uint8_t out[2] = { reg | READ, 0 }, in[2] = { 0, 0 };

	if (imu_spi(device, in, out, 2))
		debug_log("IMU: SPI transfer failed\n");
	return in[1];
}

static int reg_write(uint8_t reg, uint8_t v)
{
	uint8_t out[2] = { reg, v }, in[2];
	int r = imu_spi(device, in, out, 2);
	if (r)
		debug_log("IMU: SPI transfer failed\n");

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
	} t[4] = { { 250, RANGE_250 },
	           { 500, RANGE_500 },
	           { 1000, RANGE_1000 },
	           { 2000, RANGE_2000 } };

	for (int i = 0; i < 4; i++)
		if (t[i].dps == dps)
			return t[i].bits;

	debug_log("IMU: invalid gyro scale\n");
	return 0;
}

static int rate_set(uint32_t hz)
{
	/* the gyroscope has only the first nine */
	static const struct {
		uint32_t hz;
		uint8_t bits;
	} t[11] = { { 0, 0 },       { 12, 0x10 },  { 26, 0x20 },
	            { 52, 0x30 },   { 104, 0x40 }, { 208, 0x50 },
	            { 416, 0x60 },  { 833, 0x70 }, { 1666, 0x80 },
	            { 3333, 0x90 }, { 6666, 0xA0 } };

	uint8_t bits = 0;
	int i;

	bits_clear(CTRL2_G, RATE);
	for (i = 0; i < 9; i++)
		if (t[i].hz == hz)
			break;

	if (i < 9)
		bits = t[i].bits;
	else
		debug_log("IMU: invalid gyro rate\n");

	bits_set(CTRL2_G, bits);
	bits_clear(CTRL1_XL, 0xE0);
	bits = 0;

	for (i = 0; i < 11; i++)
		if (t[i].hz == hz)
			break;

	if (i < 11)
		bits = t[i].bits;
	else
		debug_log("IMU: invalid accel rate\n");
	return bits_set(CTRL1_XL, bits);
}

static int configure(struct imu_settings *s)
{
	bits_clear(CTRL1_XL, ACCEL_RANGE);
	bits_set(CTRL1_XL, accel_bits(s->accel));
	bits_clear(CTRL2_G, GYRO_RANGE);
	bits_set(CTRL2_G, gyro_bits(s->gyro));
	rate_set(s->rate);
	uint8_t g = gyro_bits(s->gyro), a = accel_bits(s->accel);
	s->gyro_code = g == RANGE_500  ? 1 :
	               g == RANGE_1000 ? 2 :
	               g == RANGE_2000 ? 3 :
	                                 0;
	s->accel_code = a == RANGE_16G ? 3 :
	                a == RANGE_4G  ? 1 :
	                a == RANGE_8G  ? 2 :
	                                 0;

	return 0;
}

static int init(struct imu_settings *s)
{
	device = spi_find("imu_lsm6d");
	if (device == SPI_NONE) {
		debug_log("[imu] no imu_lsm6d\n");
		return 1;
	}

	uint8_t id = reg_read(WHO_AM_I);
	if (id == LSM6DS3)
		debug_log("[imu] lsm6ds3 identified\n");
	else if (id == LSM6DSR)
		debug_log("[imu] lsm6dsr identified\n");
	else {
		debug_log("[imu] invalid id - 0x%x\n", id);
		return 1;
	}

	reg_write(CTRL4_C, SPI_ONLY);
	return configure(s);
}

static int16_t gyro_scaled(int16_t v)
{
	int32_t x = (int32_t)((double)v * 1.146845);
	return (int16_t)(x <= -0x8000 ? -0x8000 : x < 0x8000 ? x : 0x7FFF);
}

static int sample_read(struct imu_sample *s)
{
	uint8_t out[15] = { OUT_TEMP | READ }, in[15] = { 0 };
	int16_t raw[7];
	int r = imu_spi(device, in, out, 15);
	if (r)
		debug_log("IMU: SPI transfer failed\n");

	memcpy(raw, in + 1, 14); /* temperature, gyroscope, accelerometer */
	s->temperature = raw[0];

	for (int i = 0; i < 3; i++)
		s->gyro[i] = gyro_scaled(raw[1 + i]);

	memcpy(s->accel, raw + 4, 6);
	return r;
}

static int irq_on(void)
{
	return reg_write(INT1_CTRL, ACCEL_READY);
}

static int start(void)
{
	struct imu_sample s;

	sample_read(&s);

	return reg_write(INT1_CTRL, ACCEL_READY);
}

static int clear(void)
{
	return reg_write(STATUS, 0);
}

static int stop(void)
{
	return reg_write(INT1_CTRL, 0);
}

static int one(void)
{
	return 1;
}

static int wom_on(uint32_t threshold, float rate)
{
	(void)threshold;
	(void)rate;

	return 1;
}

static int fifo_bit(void)
{
	return reg_read(FIFO_STATUS2) & 1;
}

static int sleep_set(bool on)
{
	if (!on)
		return bits_clear(CTRL4_C, SLEEP);

	bits_clear(CTRL1_XL, 0xE0);
	bits_clear(CTRL2_G, RATE);

	return bits_set(CTRL4_C, SLEEP);
}

static int reset(void)
{
	int r = bits_set(CTRL3_C, RESET);

	vTaskDelay(100 + 1);

	return r;
}

const struct imu_driver imu_lsm6d = {
	"lsm6ds3us", init,     start,     clear,       irq_on, stop,
	one,         wom_on,   configure, sleep_set,   reset,  one,
	one,         fifo_bit, fifo_bit,  sample_read,
};
