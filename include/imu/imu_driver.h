/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef IMU_DRIVER_H
#define IMU_DRIVER_H

#include <stdbool.h>
#include <stdint.h>

/* degrees/s, g, Hz; configure() fills in the codes 0 to 3, the same for every sensor */
struct imu_settings {
	uint32_t gyro;
	uint8_t gyro_code;
	uint32_t accel;
	uint8_t accel_code;
	uint32_t rate;
};

struct imu_sample {
	int16_t accel[3], temperature, gyro[3];
};

/* every routine returns 0 when it went well */
struct imu_driver {
	const char *name;
	int (*init)(struct imu_settings *); /* find the sensor and set it up */
	int (*start)(void);                 /* interrupt for every sample */
	int (*clear)(void);                 /* take back the interrupt */
	int (*irq_on)(void);                /* (never called) */
	int (*stop)(void);                  /* no interrupts */
	int (*wom_off)(void);
	int (*wom_on)(uint32_t threshold, float rate); /* wake-on-motion */
	int (*configure)(struct imu_settings *);       /* ranges and rate */
	int (*sleep)(bool on);
	int (*reset)(void);
	int (*after_configure)(void);
	int (*fifo_reset)(void);      /* (never called) */
	int (*fifo_overflowed)(void); /* (never called) */
	int (*fifo_empty)(void);      /* (never called) */
	int (*read)(struct imu_sample *);
};

int imu_spi(uint8_t device, void *in, const void *out, uint32_t n);
#endif
