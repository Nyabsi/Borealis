/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "imu_invensense.h"
#include "debug.h"
#include "device.h"
#include "fault.h"
#include "pins.h"
#include "spi.h"
#include "imu_driver.h"
#include <string.h>
#include <delay.h>
#include "FreeRTOS.h"
#include "task.h"

#define ICM20602 0x12
#define MPU6500 0x70

enum {
	SMPLRT_DIV = 0x19,
	CONFIG = 0x1A,
	GYRO_CONFIG = 0x1B,
	ACCEL_CONFIG = 0x1C,
	INT_PIN_CFG = 0x37,
	INT_ENABLE = 0x38,
	INT_STATUS = 0x3A,
	ACCEL_XOUT_H = 0x3B,
	FIFO_COUNT_H = 0x72,
	SIGNAL_PATH_RESET = 0x68,
	ACCEL_INTEL_CTRL = 0x69,
	USER_CTRL = 0x6A,
	PWR_MGMT_1 = 0x6B,
	PWR_MGMT_2 = 0x6C,
	WHO_AM_I = 0x75,
	ACCEL_CONFIG2 = 0x1D,
	LP_ODR = 0x1E,
	WOM_THRESHOLD = 0x1F
};

#define READ 0x80 /* with a register, to read it */

/* PWR_MGMT_1 */
enum {
	DEVICE_RESET = 0x80,
	SLEEP = 0x40,
	CYCLE = 0x20, /* wake only to measure */
	BEST_CLOCK = 0x01
};

/* PWR_MGMT_2 */
enum {
	GYRO_OFF = 0x07
};

/* SIGNAL_PATH_RESET */
enum {
	RESET_ALL = 0x07
};

/* USER_CTRL */
enum {
	FIFO_ON = 0x40,
	SPI_ONLY = 0x10,
	FIFO_RESET = 0x04
};

/* INT_PIN_CFG */
enum {
	LATCHED = 0x20,
	ANY_READ_CLEARS = 0x10
};

/* INT_ENABLE and INT_STATUS */
enum {
	MOTION = 0x40,
	FIFO_OVERFLOW = 0x10,
	DATA_READY = 0x01
};

/* ACCEL_INTEL_CTRL */
enum {
	MOTION_ON = 0x80,
	MOTION_COMPARE = 0x40 /* with the sample before */
};

/* GYRO_CONFIG and ACCEL_CONFIG */
enum {
	RANGE = 0x18
};

/* fast is the same sensor on a faster clock (MPU-6500 only) */
static uint8_t chip, device = SPI_FLASH, fast = SPI_FLASH;

static bool reg_write(uint8_t reg, uint8_t v)
{
	uint8_t m[2] = { reg & 0x7F, v };
	const struct spi_part tx[2] = { { m, 2 }, { 0, 0 } };

	return spi_transfer(device, 0, tx);
}

static bool reg_read(uint8_t reg, uint8_t *v)
{
	uint8_t m[2] = { reg | READ, 0 }, in[2] = { 0 };
	const struct spi_part tx[2] = { { m, 2 }, { 0, 0 } },
			      rx[2] = { { in, 2 }, { 0, 0 } };
	bool ok = spi_transfer(device, rx, tx);
	*v = ok ? in[1] : 0;
	return ok;
}

static bool reg_change(uint8_t reg, uint8_t set, uint8_t clear)
{
	uint8_t v;
	return reg_read(reg, &v) && reg_write(reg, (v & ~clear) | set);
}

static bool regs_read(uint8_t reg, void *to, uint32_t n)
{
	static const uint8_t ones[16] = { [0 ... 15] = 0xFF };
	uint8_t m = reg | READ, in;
	const struct spi_part tx[3] = { { &m, 1 }, { ones, n }, { 0, 0 } },
			      rx[3] = { { &in, 1 }, { to, n }, { 0, 0 } };
	return spi_transfer(fast, rx, tx);
}

static uint8_t lookup(uint32_t v, const uint16_t t[][2], int n,
                      const char *error)
{
	for (int i = 0; i < n; i++)
		if (t[i][0] == v)
			return t[i][1];

	debug_log("%s", error);
	return 0;
}

static uint8_t rate_bits(uint32_t v)
{
	static const uint16_t t[][2] = { { 250, 3 }, { 500, 1 }, { 1000, 0 } };

	return lookup(v, t, 3, "IVNS: Invalid rate\n");
}

static uint8_t gyro_bits(uint32_t v)
{
	static const uint16_t t[][2] = {
		{ 250, 0 }, { 500, 8 }, { 1000, 0x10 }, { 2000, 0x18 }
	};
	return lookup(v, t, 4, "IVNS: Invalid scale\n");
}

static uint8_t accel_bits(uint32_t v)
{
	static const uint16_t t[][2] = {
		{ 2, 0 }, { 4, 8 }, { 8, 0x10 }, { 16, 0x18 }
	};
	return lookup(v, t, 4, "IVNS: Invalid scale\n");
}

static int sensor_configure(struct imu_settings *s)
{
	reg_change(ACCEL_CONFIG, accel_bits(s->accel), RANGE);
	reg_change(GYRO_CONFIG, gyro_bits(s->gyro), RANGE);
	reg_write(SMPLRT_DIV, rate_bits(s->rate));
	s->gyro_code = gyro_bits(s->gyro) >> 3;
	s->accel_code = accel_bits(s->accel) >> 3;

	return 0;
}

static uint8_t who(void)
{
	reg_read(WHO_AM_I, &chip);
	return chip;
}

static int sensor_init(struct imu_settings *s)
{
	sensor_configure(s);
	uint8_t rate = rate_bits(s->rate), gyro = gyro_bits(s->gyro),
		accel = accel_bits(s->accel);

	chip = 0;
	device = spi_find("imu_mpu6500");
	if (device != SPI_NONE && who() == MPU6500) {
		fast = spi_find("imu_mpu6500_fast");
		if (fast == SPI_NONE) {
			debug_log("IVNS: slow clock\n");
			fast = device;
		}
	} else {
		device = spi_find("imu_icm20602");
		if (device != SPI_NONE && who() == ICM20602)
			fast = device;
		else {
			device = fast = SPI_NONE;
			debug_log(chip == 0 || chip == MPU6500 ||
			                          chip == ICM20602 ?
			                  "IVNS: no spi peripheral\n" :
			                  "IVNS: Invalid ChipID\n");
			return 1;
		}
	}

	vTaskDelay(10 + 1);
	reg_write(PWR_MGMT_1, DEVICE_RESET | SLEEP);
	vTaskDelay(100 + 1);
	reg_write(SIGNAL_PATH_RESET, RESET_ALL);
	vTaskDelay(100 + 1);
	reg_write(USER_CTRL, SPI_ONLY);
	reg_write(PWR_MGMT_1, 0);
	reg_write(PWR_MGMT_1, BEST_CLOCK);
	reg_write(GYRO_CONFIG, gyro);
	reg_write(ACCEL_CONFIG, accel);
	reg_write(SMPLRT_DIV, rate);
	reg_write(CONFIG, 0x41);
	reg_write(INT_PIN_CFG, ANY_READ_CLEARS);

	if (chip == ICM20602)
		reg_write(ACCEL_INTEL_CTRL, 2);

	vTaskDelay(50 + 1);
	return 0;
}

static int sensor_start(void)
{
	reg_change(INT_PIN_CFG, LATCHED | ANY_READ_CLEARS, 0xF0);
	reg_write(INT_ENABLE, FIFO_OVERFLOW | DATA_READY);

	return 0;
}

static int sensor_stop(void)
{
	reg_write(INT_ENABLE, 0);
	return 0;
}

static int sensor_sleep(bool on)
{
	return !reg_change(PWR_MGMT_1, on ? SLEEP : 0, SLEEP);
}

static int sensor_clear_int(void)
{
	uint8_t v = 0;
	return !regs_read(INT_STATUS, &v, 1);
}

static int sensor_reset(void)
{
	bool ok = reg_write(PWR_MGMT_1, DEVICE_RESET | SLEEP);

	vTaskDelay(100 + 1);

	return !ok;
}

static int sensor_wom_on(uint32_t threshold, float rate)
{
	static const float rates[12] = { 0.24f, 0.49f, 0.98f,  1.95f,
	                                 3.91f, 7.81f, 15.63f, 31.25f,
	                                 62.5f, 125,   250,    500 };
	uint8_t code = 0;
	bool found = false;

	for (uint8_t i = 0; i < 12; i++)
		if (!(rates[i] > rate)) {
			code = i;
			found = true;
		}
	if (!found)
		debug_log("IVNS: invalid LP_ODR\n");

	uint8_t v = chip == ICM20602 ? 2 : 0;
	if (!reg_change(PWR_MGMT_1, 0, SLEEP))
		return 1;
	if (!reg_change(PWR_MGMT_1, 0, SLEEP | CYCLE))
		return 1;
	if (!reg_write(PWR_MGMT_2, GYRO_OFF))
		return 1;
	if (!reg_write(ACCEL_CONFIG2, 1))
		return 1;
	if (!reg_write(INT_ENABLE, MOTION))
		return 1;
	if (!reg_write(ACCEL_INTEL_CTRL, MOTION_ON | MOTION_COMPARE | v))
		return 1;
	if (!reg_write(WOM_THRESHOLD, (uint8_t)threshold))
		return 1;
	if (!reg_write(LP_ODR, code))
		return 1;
	return !reg_change(PWR_MGMT_1, CYCLE, 0);
}

static int sensor_wom_off(void)
{
	uint8_t v = chip == ICM20602 ? 2 : 0;
	bool ok = reg_change(PWR_MGMT_1, 0, CYCLE) &&
	          reg_change(PWR_MGMT_2, 0, GYRO_OFF) &&
	          reg_write(ACCEL_CONFIG2, 8) && reg_write(INT_ENABLE, 0) &&
	          reg_write(ACCEL_INTEL_CTRL, v) &&
	          reg_write(WOM_THRESHOLD, 0) &&
	          reg_write(ACCEL_INTEL_CTRL, v) && reg_write(LP_ODR, 0);

	vTaskDelay(35 + 1);

	return !ok;
}

static int sensor_read(struct imu_sample *s)
{
	uint16_t *w = (uint16_t *)s;
	bool ok = regs_read(ACCEL_XOUT_H, s, sizeof *s);

	for (int i = 0; i < 7; i++)
		w[i] = ok ? (uint16_t)(w[i] << 8 | w[i] >> 8) : 0;
	return !ok;
}

static int sensor_one(void)
{
	return 1;
}

static int sensor_zero(void)
{
	return 0;
}

static int sensor_fifo_reset(void)
{
	reg_write(USER_CTRL, FIFO_ON | FIFO_RESET);
	return 0;
}

static int sensor_fifo_overflowed(void)
{
	uint8_t v = 0;

	regs_read(INT_STATUS, &v, 1);
	return (v & FIFO_OVERFLOW) != 0;
}

static int sensor_fifo_empty(void)
{
	uint8_t n[2] = { 0, 0 };

	return !regs_read(FIFO_COUNT_H, n, 2) || !(n[0] | n[1]);
}

const struct imu_driver imu_invensense = {
	"invensense",      sensor_init,
	sensor_start,      sensor_clear_int,
	sensor_one,        sensor_stop,
	sensor_wom_off,    sensor_wom_on,
	sensor_configure,  sensor_sleep,
	sensor_reset,      sensor_zero,
	sensor_fifo_reset, sensor_fifo_overflowed,
	sensor_fifo_empty, sensor_read,
};
