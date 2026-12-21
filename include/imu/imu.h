/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef IMU_H
#define IMU_H

#include "common.h"

enum {
	IMU_MOVED = 1
};

bool imu_suspended(void);
bool imu_still(void);
uint32_t imu_rate(void);
uint32_t imu_accel_scale(void);
uint32_t imu_gyro_scale(void);
uint8_t imu_gyro_code(void);
uint8_t imu_accel_code(void);
void imu_start(void);
void imu_resume(void);
void imu_suspend(bool wake_on_motion);
void imu_print(void);
void imu_isr(uint8_t pin);
void imu_time(uint32_t t);
bool imu_listen(void (*f)(uint32_t), uint32_t events);
bool imu_set_rate(uint32_t hz);
bool imu_set_gyro_scale(uint32_t dps);
bool imu_set_accel_scale(uint32_t g);
void imu_mode(uint32_t mode);
void imu_begin(void);
void imu_step(void);

#endif
