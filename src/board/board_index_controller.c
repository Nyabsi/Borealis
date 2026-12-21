/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "board_id.h"
#include "adc.h"
#include "config.h"
#include "inputs.h"
#include "pins.h"
#include "schedule_beams.h"

/*
 * One wiring for every Index Controller. What differs between revisions,
 * and between the left and the right one, is set here from the hardware
 * ID 0x11RRSSTT, which holds the revision, the variant bits (bit 0 for the
 * left hand) and the light sensor type. The values are those of Valve's firmware.
 */

/* places in BOARD_ADC */
enum {
	ADC_STICK_X = 2,
	ADC_STICK_Y = 3,
	ADC_SQUEEZE = 4
};

static uint8_t revision(uint32_t hwid)
{
	return (uint8_t)(hwid >> 16);
}

/* before the pins are set up */
void board_name_from_hwid(uint32_t hwid)
{
	if (revision(hwid) == 0x08)
		/* the squeeze sensor shares the thumbstick's supply */
		adc_supply(ADC_SQUEEZE, 35, 250);
	else if (revision(hwid) != 0x09) {
		/* always powered */
		adc_supply(ADC_STICK_X, PIN_NONE, 0);
		adc_supply(ADC_STICK_Y, PIN_NONE, 0);
		adc_supply(ADC_SQUEEZE, PIN_NONE, 0);
	}
}

const char *board_product(void)
{
	return "Index Controller";
}

static void force_curves(float thumb_a, float thumb_b, float thumb_c,
                         float grip_a, float grip_b, float grip_c)
{
	config_set_float("fsr_thumb_A", thumb_a);
	config_set_float("fsr_thumb_B", thumb_b);
	config_set_float("fsr_thumb_C", thumb_c);
	config_set_float("fsr_grip_A", grip_a);
	config_set_float("fsr_grip_B", grip_b);
	config_set_float("fsr_grip_C", grip_c);
}

/* the first revision keeps the code's own charger and gauge settings */
static void revision_08(bool left)
{
	static const char *const dropped[] = {
		"charge_voltage_limit_mv",
		"recharge_voltage_mv",
		"charge_current_ma",
		"charging_low_temp_threshold_c",
		"charge_current_low_temp_ma",
		"charging_high_temp_threshold_c",
		"charge_current_high_temp_ma",
		"charge_current_nominal_usb_ma",
		"charge_current_nominal_ac_ma",
		"charge_term_current_ma",
		"sys_min_voltage_mv",
		"batt_percentage_auto_off",
		"battery_mv_minimum",
		"bq27421_design_capacity",
		"bq27421_design_energy",
		"bq27421_terminate_voltage",
	};

	config_set("sensor_env_on_pin_a", 0x128AA00);
	config_set("bq27421_taper_rate", 36);

	for (unsigned i = 0; i < sizeof dropped / sizeof *dropped; i++)
		config_remove(dropped[i]);

	config_set("trackpad", left ? 7 : 6);
	config_set("finger_type", left ? 6 : 5);

	if (left) {
		config_set("thumbstick_flip_x", 0);
		config_set("thumbstick_flip_y", 0);
	}
}

void board_hwid_settings(uint32_t hwid)
{
	uint8_t rev = revision(hwid), variant = (uint8_t)(hwid >> 8);
	bool left = variant & 1;
	bool no_power_line = (rev == 0x0B || rev == 0x0C) && (variant & 2);
	bool late_fingers = rev == 0x0A || rev >= 0x0D ||
	                    (rev == 0x0C && (variant & 4));

	if (rev == 0x08)
		revision_08(left);
	else {
		if (rev == 0x09)
			force_curves(-0.145f, 0.98f, 0.14f, -0.145f, 0.98f,
			             0.14f);
		else if (rev == 0x0B)
			force_curves(-0.1f, 0.98f, 0.14f, -0.17f, 0.94f, 0.14f);
		else
			force_curves(-0.245f, 0.91f, 0.2692f, -0.255f, 0.92f,
			             0.2772f);
		if (no_power_line)
			board_place_remove(F_SYSTEM_BUTTON);
		if (rev == 0x09)
			config_set("finger_type", left ? 8 : 7);
		else if (late_fingers)
			config_set("finger_type", left ? 12 : 11);
		else
			config_set("finger_type", left ? 10 : 9);

		config_set("beam_scheduling", BEAMS_ON);
		if (left) {
			config_set("sensor_enable", 0x1FFF7FE);
			config_set("sensor_env_on_pin_a", 0xFF7FAA);
			config_set("trackpad", 9);
			config_set("thumbstick_flip_x", 0);
			config_set("thumbstick_flip_y", 1);
			config_set("thumbstick_rotation", (uint32_t)-90);
		} else {
			config_set("sensor_enable", 0x3FBFFBE);
			config_set("sensor_env_on_pin_a", 0x24000);
			config_set("trackpad", 8);
			config_set("thumbstick_flip_x", 1);
			config_set("thumbstick_flip_y", 1);
		}
	}

	if ((hwid & 0xFF) == 6)
		config_set("bwd_config", 0x3D2B);
}
