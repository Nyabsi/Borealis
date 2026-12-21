/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "fpga_config.h"
#include "config.h"
#include "fpga_driver.h"
#include "pins.h"
#include <string.h>

/* edges */
enum {
	FALLING = 1,
	RISING = 2,
	BOTH = 3
};

/* what drives a pin set as an output */
enum {
	USE_LEVEL = 0,
	USE_LED = 1,
	USE_TIMER = 2,
	USE_CAMERA_0 = 3,
	USE_CAMERA_1 = 4
};

/* in sync_use, the pin and its edge */
enum {
	V_SYNC_EDGE = 0,
	CAMERA_0_EDGE = 1,
	ISP_0_EDGE = 3,
	CAMERA_1_EDGE = 4,
	ISP_1_EDGE = 5,
	V_SYNC_PIN = 8,
	CAMERA_0_PIN = 9,
	ISP_0_PIN = 0x0B,
	CAMERA_1_PIN = 0x0C,
	ISP_1_PIN = 0x0D
};

static uint8_t sync_use[22];

static struct {
	uint8_t out[14], use[14];
} pin_use;

static uint8_t edge(const char *s)
{
	if (!strncmp(s, "rising_edge", 32))
		return RISING;
	if (!strncmp(s, "falling_edge", 32))
		return FALLING;
	if (!strncmp(s, "both_edges", 32))
		return BOTH;
	return 0;
}

static void pin_setting(const char *s, uint8_t n)
{
	uint8_t *y = sync_use, out = 0, use = USE_LEVEL;

	if (!strncmp(s, "gpio_out", 32))
		out = 1;
	else if (!strncmp(s, "led", 32)) {
		out = 1;
		use = USE_LED;
	} else if (!strncmp(s, "camera_0_sync", 32)) {
		y[CAMERA_0_PIN] = n;
		y[CAMERA_0_EDGE] = 0;
		y[0x12] = n;
		y[0x10] = 0;
		y[0x14] = 0xF;
	} else if (!strncmp(s, "camera_1_sync", 32)) {
		y[CAMERA_1_PIN] = n;
		y[CAMERA_1_EDGE] = 0;
		y[0x13] = n;
		y[0x11] = 0;
		y[0x15] = 0xF;
	} else if (!strncmp(s, "camera_0_isp_sync", 32)) {
		out = 1;
		use = USE_CAMERA_0;
		y[ISP_0_PIN] = 0xC;
		y[ISP_0_EDGE] = RISING;
	} else if (!strncmp(s, "camera_1_isp_sync", 32)) {
		out = 1;
		use = USE_CAMERA_1;
		y[ISP_1_PIN] = 0xD;
		y[ISP_1_EDGE] = RISING;
	} else if (!strncmp(s, "v_sync", 32)) {
		y[V_SYNC_PIN] = n;
		y[V_SYNC_EDGE] = 0;
	} else if (!strncmp(s, "blTimer", 32)) {
		out = 1;
		use = USE_TIMER;
	}

	pin_use.out[n] = out;
	pin_use.use[n] = use;
}

static void pin_settings(void)
{
	char name[24] = "fpga_gpio_", *e = name + 10;
	const char *s;

	for (uint8_t n = 0; n < 14; n++) {
		char *k = e;

		if (n + 1 >= 10)
			*k++ = '1';

		*k++ = '0' + (n + 1) % 10;
		*k = 0;
		s = config_text(name);
		pin_setting(*s ? s : "gpio_in", n);
	}

	if (*(s = config_text("camera_0_sync_edge")))
		sync_use[CAMERA_0_EDGE] = sync_use[0x10] = edge(s);
	if (*(s = config_text("camera_1_sync_edge")))
		sync_use[CAMERA_1_EDGE] = sync_use[0x11] = edge(s);
	if (*(s = config_text("v_sync_edge")))
		sync_use[V_SYNC_EDGE] = edge(s);
}

__attribute__((minsize, noinline)) bool fpga_routing_write(const uint8_t *y)
{
	uint16_t v = 0;
	bool ok = fpga_reg_write(FR_SYNC_PINS_HIGH,
	                         (y[0xF] & 15) << 12 | (y[0xE] & 15) << 8 |
	                                 (y[0xD] & 15) << 4 | (y[0xC] & 15));

	ok &= fpga_reg_write(FR_SYNC_PINS_LOW,
	                     (y[0xB] & 15) << 12 | (y[0xA] & 15) << 8 |
	                             (y[9] & 15) << 4 | (y[8] & 15));
	ok &= fpga_reg_write(FR_SYNC_EDGES,
	                     (y[7] & 3) << 14 | (y[6] & 3) << 12 |
	                             (y[5] & 3) << 10 | (y[4] & 3) << 8 |
	                             (y[3] & 3) << 6 | (y[2] & 3) << 4 |
	                             (y[1] & 3) << 2 | (y[0] & 3));
	ok &= fpga_reg_read(FR_CAMERA_0, &v, 1);
	ok &= fpga_reg_write(FR_CAMERA_0, v | (y[0x10] & 3) << 8 |
	                                          (y[0x12] & 15) << 4 |
	                                          (y[0x14] & 15));
	ok &= fpga_reg_read(FR_CAMERA_1, &v, 1);
	ok &= fpga_reg_write(FR_CAMERA_1, v | (y[0x11] & 3) << 8 |
	                                          (y[0x13] & 15) << 4 |
	                                          (y[0x15] & 15));
	return ok;
}

static void routing(void)
{
	fpga_routing_write(sync_use);
}

__attribute__((minsize, noinline)) bool fpga_routing_read(uint8_t *y)
{
	uint16_t v;
	bool ok = true;

	memset(y, 0, 22);

	if (fpga_reg_read(FR_SYNC_PINS_HIGH, &v, 1)) {
		y[0xF] = v >> 12;
		y[0xE] = v >> 8 & 15;
		y[0xD] = v >> 4 & 15;
		y[0xC] = v & 15;
	} else
		ok = false;
	if (fpga_reg_read(FR_SYNC_PINS_LOW, &v, 1)) {
		y[0xB] = v >> 12;
		y[0xA] = v >> 8 & 15;
		y[9] = v >> 4 & 15;
		y[8] = v & 15;
	} else
		ok = false;
	if (fpga_reg_read(FR_SYNC_EDGES, &v, 1)) {
		y[7] = v >> 14;
		y[6] = v >> 12 & 3;
		y[5] = v >> 10 & 3;
		y[4] = v >> 8 & 3;
		y[3] = v >> 6 & 3;
		y[2] = v >> 4 & 3;
		y[1] = v >> 2 & 3;
		y[0] = v & 3;
	}

	if (fpga_reg_read(FR_CAMERA_0, &v, 1)) {
		y[0x10] = v >> 8 & 3;
		y[0x12] = v >> 4 & 15;
		y[0x14] = v & 15;
	} else
		ok = false;
	if (fpga_reg_read(FR_CAMERA_1, &v, 1)) {
		y[0x11] = v >> 8 & 3;
		y[0x13] = v >> 4 & 15;
		y[0x15] = v & 15;
	} else
		ok = false;
	return ok;
}

static void pins_apply(void)
{
	const uint8_t *u = pin_use.use;
	uint16_t v = 0;

	fpga_reg_read(FR_PIN_USE_HIGH, &v, 1);
	fpga_reg_write(FR_PIN_USE_HIGH, (u[9] & 7) << 12 | (u[8] & 7) << 9 |
	                                        (u[7] & 7) << 6 |
	                                        (u[6] & 7) << 3 | (u[5] & 7));
	fpga_reg_read(FR_PIN_USE_LOW, &v, 1);
	fpga_reg_write(FR_PIN_USE_LOW, (u[4] & 7) << 12 | (u[3] & 7) << 9 |
	                                       (u[2] & 7) << 6 |
	                                       (u[1] & 7) << 3 | (u[0] & 7));
	fpga_reg_read(FR_PIN_OUTPUT, &v, 1);
	v &= 0xC000;

	for (int n = 0; n < 14; n++)
		v |= (pin_use.out[n] & 1) << n;

	fpga_reg_write(FR_PIN_OUTPUT, v);
}

void fpga_configure(const struct lep_settings *l)
{
	bool b = l->variant == SENSOR_TS4231 || l->variant == SENSOR_TS4631,
	     c = l->variant == SENSOR_KILO || l->variant == SENSOR_KILO_2_LP ||
	         l->variant == SENSOR_SFH5750;
	uint16_t v = 0, ignored;

	fpga_reg_change(0x22, 0x010F, 0x000F);
	if (fpga_reg_read(FR_SENSORS, &v, 1)) {
		v &= ~0xFB08;
		v |= l->edge_is_end << 3 | l->active_high << 8 |
		     (!b && !c) << 9 | b << 11 | c << 12 |
		     (l->variant == SENSOR_TS4631) << 13 |
		     (l->variant == 4 || l->variant == 7) << 14 |
		     (l->variant == SENSOR_KILO ||
		      l->variant == SENSOR_KILO_2_LP)
		             << 15;
		fpga_reg_read(FR_SENSORS, &ignored, 1);
		fpga_reg_write(FR_SENSORS, v);
	}

	fpga_reg_write(FR_PULSE, l->pulse_begin | l->pulse_end << 8);
	if (fpga_reg_write(FR_ENABLE_LOW, l->enable))
		fpga_reg_write(FR_ENABLE_HIGH, l->enable >> 16);
	if (fpga_reg_write(FR_ENV_ON_A_LOW, l->env_on_a))
		fpga_reg_write(FR_ENV_ON_A_HIGH, l->env_on_a >> 16);

	fpga_reg_write(FR_BWD, l->bwd);
	pin_settings();
	routing();
	pins_apply();
	/* haptics waits for the FPGA's pin 4 to go low */
	pin_set_active(23, true);
}

void fpga_routing(void)
{
	routing();
}

void fpga_routing_off(void)
{
	uint8_t y[sizeof sync_use];

	memcpy(y, sync_use, sizeof y);
	memset(y, 0, 8);
	fpga_routing_write(y);
}
