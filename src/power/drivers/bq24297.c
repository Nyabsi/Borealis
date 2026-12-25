/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "bq24297.h"
#include "board_def.h"
#include "debug.h"
#include "i2c.h"
#include "ticks.h"
#include <delay.h>
#include <string.h>

/* registers */
enum {
	INPUT = 0,
	POWER_CONFIG = 1,
	FAST_CURRENT = 2,
	SLOW_CURRENT = 3, /* before and at the end of charging */
	CHARGE_VOLTAGE = 4,
	TIMERS = 5,
	THERMAL = 6,
	MISC = 7,
	STATUS = 8,
	FAULTS = 9,
	PART = 10
};

/* INPUT */
enum {
	HIZ = 0x80,
	INPUT_LIMIT = 0x07
};

/* POWER_CONFIG */
enum {
	KICK = 0x40,
	OTG = 0x20,
	CHARGE = 0x10,
	SYS_MIN_400 = 0x08, /* mV over 3000, added up */
	SYS_MIN_200 = 0x04,
	SYS_MIN_100 = 0x02,
	BOOST_1A5 = 0x01
};

/* FAST_CURRENT */
enum {
	FAST_MA = 0xFC,
	FIFTH = 0x01 /* charge at 20 % */
};

/* CHARGE_VOLTAGE */
enum {
	CHARGE_MV = 0xFE,
	PRECHARGE_3V0 = 0x02,
	RECHARGE_300MV = 0x01
};

/* TIMERS */
enum {
	TERMINATE = 0x80,
	WATCHDOG = 0x30,
	CHARGE_TIMER = 0x08
};

/* MISC */
enum {
	DETECT = 0x80,
	BATFET_OFF = 0x20,
	MASK_CHARGE_FAULT = 0x02,
	MASK_BATTERY_FAULT = 0x01
};

/* STATUS */
enum {
	IN_DPM = 0x08,
	POWER_GOOD = 0x04,
	TOO_HOT = 0x02,
	VSYS_LOW = 0x01
};

/* our own answer, the others are from i2c.c */
enum {
	REFUSED = 3
};

static struct {
	uint8_t ok;      /* found, and a known kind */
	uint8_t reg[11]; /* the registers as last read or written */
	uint8_t dev;
} c = { .dev = 0xFF };

static uint8_t rd(uint8_t r)
{
	return i2c_dev_read(c.dev, r, &c.reg[r], 1);
}

static uint8_t change(uint8_t r, uint8_t clear, uint8_t set)
{
	uint8_t code = i2c_dev_read(c.dev, r, &c.reg[r], 1), v;
	if (code)
		return code;

	v = (uint8_t)((c.reg[r] & ~clear) | set);
	code = i2c_dev_write(c.dev, r, &v, 1);
	if (!code)
		c.reg[r] = v;
	return code;
}

static void bit(uint8_t *out, uint8_t r, uint8_t mask, bool set)
{
	*out = 3;
	if (rd(r))
		return;

	*out = (c.reg[r] & mask) ? set : !set;
}

static uint8_t two(uint8_t *out, uint8_t r, uint8_t shift)
{
	uint8_t code;

	*out = 5;
	if ((code = rd(r)))
		return code;

	*out = (c.reg[r] >> shift) & 3;
	return 0;
}

static void bq24_battery_fault_irq(uint8_t *out)
{
	bit(out, MISC, MASK_BATTERY_FAULT, 0);
}

static void bq24_batfet_on(uint8_t *out)
{
	bit(out, MISC, BATFET_OFF, 0);
}

static void bq24_precharge_3v0(uint8_t *out)
{
	bit(out, CHARGE_VOLTAGE, PRECHARGE_3V0, 1);
}

static void bq24_recharge_300mv(uint8_t *out)
{
	bit(out, CHARGE_VOLTAGE, RECHARGE_300MV, 1);
}

static void bq24_bit_2_1(uint8_t *out)
{
	bit(out, FAST_CURRENT, 0x02, 0);
}

static uint8_t bq24_ts_profile(uint8_t *out)
{
	return two(out, THERMAL, 2);
}

static void bq24_boost_limit_1a5(uint8_t *out)
{
	bit(out, POWER_CONFIG, BOOST_1A5, 1);
}

static void bq24_charging_off(uint8_t *out)
{
	bit(out, POWER_CONFIG, CHARGE, 0);
}

static void bq24_termination_off(uint8_t *out)
{
	bit(out, TIMERS, TERMINATE, 0);
}

uint8_t bq24_charge_state(uint8_t *out)
{
	return two(out, STATUS, 4);
}

static void bq24_dpm(uint8_t *out)
{
	bit(out, STATUS, IN_DPM, 1);
}

static void bq24_bit_2_0(uint8_t *out)
{
	bit(out, FAST_CURRENT, FIFTH, 0);
}

static uint8_t bq24_timer_hours(uint8_t *out)
{
	return two(out, TIMERS, 1);
}

static void bq24_otg_off(uint8_t *out)
{
	bit(out, POWER_CONFIG, OTG, 0);
}

void bq24_power_bad(uint8_t *out)
{
	bit(out, STATUS, POWER_GOOD, 0);
}

static void bq24_dpdm_detecting(uint8_t *out)
{
	bit(out, MISC, 0x40, 1);
}

static void bq24_timer_off(uint8_t *out)
{
	bit(out, TIMERS, CHARGE_TIMER, 0);
}

static uint8_t bq24_bits_6_10(uint8_t *out)
{
	return two(out, THERMAL, 0);
}

static void bq24_thermal(uint8_t *out)
{
	bit(out, STATUS, TOO_HOT, 1);
}

uint8_t bq24_vbus(uint8_t *out)
{
	return two(out, STATUS, 6);
}

static void bq24_vsys_ok(uint8_t *out)
{
	bit(out, STATUS, VSYS_LOW, 0);
}

static uint8_t bq24_watchdog(uint8_t *out)
{
	return two(out, TIMERS, 4);
}

static void bq24_bit_7_0(uint8_t *out)
{
	*out = 3;
	if (rd(MISC))
		return;

	*out = 1;
}

static void bq24_not_hiz(uint8_t *out)
{
	*out = 3;
	if (rd(INPUT))
		return;

	c.reg[INPUT] &= HIZ;
	*out = (c.reg[INPUT] & HIZ) ? 0 : 1;
}

void bq24_faults(uint8_t *out) /* reading clears them */
{
	*out = 4;
	if (rd(FAULTS))
		return;

	*out = c.reg[FAULTS];
}

static void bq24_revision(uint8_t *out)
{
	*out = 3;
	if (rd(PART))
		return;

	*out = (c.reg[PART] & 7) ? 1 : 0;
}

static uint8_t bq24_part(uint8_t *out)
{
	uint8_t code;

	*out = 4;
	if ((code = rd(PART)))
		return code;

	*out = (c.reg[PART] & 0xE0) == 0x20 ? 0 :
	       (c.reg[PART] & 0xE0) == 0x60 ? 1 :
	                                      2;
	return 0;
}

uint8_t bq24_input_limit_code(uint8_t *out) /* 1 to 8 */
{
	uint8_t code;

	*out = 0;
	if ((code = rd(INPUT)))
		return code;

	*out = (uint8_t)((c.reg[INPUT] & INPUT_LIMIT) + 1);
	return 0;
}

uint16_t bq24_input_limit_ma(int code)
{
	static const uint16_t ma[9] = { 0,    100,  150,  500, 900,
	                                1000, 1500, 2000, 3000 };

	return (unsigned)code < 9 ? ma[code] : 0;
}

static void bq24_thermal_limit(uint32_t *out)
{
	*out = 0;
	if (!rd(THERMAL))
		*out = 0x11C6 + ((c.reg[THERMAL] & 0xF0u) << 2);
}

static void bq24_charge_mv(uint32_t *out)
{
	*out = 0;
	if (!rd(CHARGE_VOLTAGE))
		*out = 3504 +
		       ((c.reg[CHARGE_VOLTAGE] & (uint32_t)CHARGE_MV) << 2);
}

static void bq24_precharge_ma(uint32_t *out)
{
	*out = 0;
	if (!rd(SLOW_CURRENT))
		*out = 128 + ((c.reg[SLOW_CURRENT] & 0xF0u) << 3);
}

static void bq24_term_ma(uint32_t *out)
{
	*out = 0;
	if (!rd(SLOW_CURRENT))
		*out = 128 + ((c.reg[SLOW_CURRENT] & 0x0Fu) << 7);
}

uint8_t bq24_fast_ma(uint32_t *out)
{
	uint8_t code;

	*out = 0;
	if ((code = rd(FAST_CURRENT)))
		return code;

	*out = 512 + ((c.reg[FAST_CURRENT] & (uint32_t)FAST_MA) << 4);
	if (c.reg[FAST_CURRENT] & FIFTH)
		*out = (uint32_t)((double)*out * 0.2);
	return 0;
}

static uint8_t bq24_sys_min_mv(uint32_t *out)
{
	uint8_t code;

	*out = 0;
	if ((code = rd(POWER_CONFIG)))
		return code;

	*out = 3000;
	if (c.reg[POWER_CONFIG] & SYS_MIN_400)
		*out = 3400;
	if (c.reg[POWER_CONFIG] & SYS_MIN_200)
		*out += 200;
	if (c.reg[POWER_CONFIG] & SYS_MIN_100)
		*out += 100;
	return 0;
}

static uint8_t bq24_input_mv(uint32_t *out)
{
	uint8_t code;

	*out = 0;
	if ((code = rd(INPUT)))
		return code;

	*out = 3880;
	if (c.reg[INPUT] & 0x40)
		*out = 4520;
	if (c.reg[INPUT] & 0x20)
		*out += 320;
	if (c.reg[INPUT] & 0x10)
		*out += 160;
	if (c.reg[INPUT] & 0x08)
		*out += 80;
	return 0;
}

void bq24_report(uint8_t out[58])
{
	uint32_t v[7];
	uint8_t code;

	bq24_precharge_ma(&v[0]);
	bq24_term_ma(&v[1]);
	bq24_charge_mv(&v[2]);
	bq24_input_mv(&v[3]);
	bq24_sys_min_mv(&v[4]);
	bq24_fast_ma(&v[5]);
	bq24_thermal_limit(&v[6]);
	memcpy(out, v, sizeof v);
	bq24_not_hiz(out + 0x1E);
	bq24_otg_off(out + 0x1F);
	bq24_charging_off(out + 0x20);
	bq24_faults(out + 0x21);
	bq24_faults(out + 0x22);
	bq24_boost_limit_1a5(out + 0x23);
	bq24_bit_2_1(out + 0x24);
	bq24_bit_2_0(out + 0x25);
	bq24_precharge_3v0(out + 0x26);
	bq24_recharge_300mv(out + 0x27);
	bq24_termination_off(out + 0x28);
	bq24_watchdog(out + 0x29);
	bq24_timer_off(out + 0x2A);
	bq24_timer_hours(out + 0x2B);
	bq24_ts_profile(out + 0x2C);
	bq24_bits_6_10(out + 0x2D);
	bq24_dpdm_detecting(out + 0x2E);
	bq24_batfet_on(out + 0x2F);
	bq24_bit_7_0(out + 0x30);
	bq24_battery_fault_irq(out + 0x31);
	bq24_vbus(out + 0x32);
	bq24_charge_state(out + 0x33);
	bq24_dpm(out + 0x34);
	bq24_power_bad(out + 0x35);
	bq24_thermal(out + 0x36);
	bq24_vsys_ok(out + 0x37);
	bq24_part(out + 0x38);
	bq24_revision(out + 0x39);
	bq24_input_limit_code(&code);
	uint16_t ma = bq24_input_limit_ma((int8_t)code);
	memcpy(out + 0x1C, &ma, 2);
}

static uint8_t choice(uint32_t x, uint8_t r, uint8_t mask, uint8_t for0,
                      uint8_t for1)
{
	if (x > 1)
		return REFUSED;
	return change(r, mask, x ? for1 : for0);
}

uint8_t bq24_irq_battery_fault(uint32_t x)
{
	return choice(x, MISC, MASK_BATTERY_FAULT, MASK_BATTERY_FAULT, 0);
}

uint8_t bq24_irq_charge_fault(uint32_t x)
{
	return choice(x, MISC, MASK_CHARGE_FAULT, MASK_CHARGE_FAULT, 0);
}

uint8_t bq24_detect(void)
{
	return change(MISC, DETECT, DETECT);
}

uint8_t bq24_batfet_off(uint32_t x)
{
	return choice(x, MISC, BATFET_OFF, BATFET_OFF, 0);
}

uint8_t bq24_recharge(uint32_t x)
{
	return choice(x, CHARGE_VOLTAGE, RECHARGE_300MV, 0, RECHARGE_300MV);
}

uint8_t bq24_set_watchdog(uint32_t x) /* 0 off, 1 40 s, 2 80 s, 3 160 s */
{
	if (x > 3)
		return REFUSED;
	return change(TIMERS, WATCHDOG, (uint8_t)(x << 4));
}

uint8_t bq24_kick(void)
{
	uint8_t code = change(POWER_CONFIG, KICK, KICK);

	delay_us(50);

	return code;
}

uint8_t bq24_set_charge_mv(uint32_t mv)
{
	if (mv - 3504 > 0x380) {
		debug_log("Bad charge voltage: %d mv\n", (int)mv);
		return REFUSED;
	}

	return change(CHARGE_VOLTAGE, CHARGE_MV,
	              (uint8_t)(((int32_t)(mv - 3504) >> 2) & CHARGE_MV));
}

uint8_t bq24_hiz(uint32_t x)
{
	uint8_t not_hiz, set;

	bq24_not_hiz(&not_hiz);
	if (!not_hiz && x == 1) {
		debug_log("bq2429x: Exiting HIZ state\n");
		set = 0;
	} else if (x == 0)
		set = HIZ;
	else if (x == 1)
		set = 0;
	else
		return REFUSED;
	return change(INPUT, HIZ, set);
}

uint8_t bq24_set_fast_ma(int32_t ma)
{
	uint8_t fifth = 0;

	if (ma > 3008) {
		debug_log("Bad fast charge: %d ma\n", (int)ma);
		return REFUSED;
	}

	if (ma < 512) {
		ma = ma * 5 + 4;
		fifth = FIFTH;
	}

	return change(FAST_CURRENT, FAST_MA | FIFTH,
	              (uint8_t)((((ma - 512) >> 4) & FAST_MA) | fifth));
}

static uint8_t set_input_code(uint32_t code)
{
	if (code < 1 || code > 8)
		return REFUSED;
	return change(INPUT, HIZ | INPUT_LIMIT, (uint8_t)(code - 1));
}

uint8_t bq24_set_input_ma(uint32_t ma) /* 0 done, 1 not */
{
	uint32_t code = ma == 100  ? 1 :
	                ma == 150  ? 2 :
	                ma == 500  ? 3 :
	                ma == 900  ? 4 :
	                ma == 1000 ? 5 :
	                ma == 1500 ? 6 :
	                ma == 2000 ? 7 :
	                ma == 3000 ? 8 :
	                             0xFFFFFFFF;
	return set_input_code(code) ? 1 : 0;
}

uint8_t bq24_set_sys_min_mv(uint32_t mv)
{
	int32_t d = (int32_t)mv - 3000;
	uint8_t v = 0;

	if ((uint32_t)d > 700) {
		debug_log("Bad sys min: %d mv\n", (int)mv);
		return REFUSED;
	}

	if (d >= 400) {
		v = SYS_MIN_400;
		d -= 400;
	}

	if (d >= 200) {
		v |= SYS_MIN_200;
		d -= 200;
	}

	if (d >= 100)
		v |= SYS_MIN_100;
	return change(POWER_CONFIG, SYS_MIN_400 | SYS_MIN_200 | SYS_MIN_100, v);
}

uint8_t bq24_set_term_ma(uint32_t ma)
{
	if (ma - 128 > 0x780) {
		debug_log("Bad charge term: %d ma\n", (int)ma);
		return REFUSED;
	}

	return change(SLOW_CURRENT, 0x0F, (uint8_t)(((ma - 128) >> 7) & 0x0F));
}

const char *bq24_vbus_name(uint32_t s)
{
	static const char *const n[] = { "unknown", "host",  "adapter",
	                                 "OTG",     "error", "not read" };
	return s < 6 ? n[s] : "invalid";
}

const char *bq24_charge_name(uint32_t s)
{
	static const char *const n[] = { "not charging",  "pre charging",
	                                 "fast charging", "charge term",
	                                 "error",         "not read" };
	return s < 6 ? n[s] : "invalid";
}

void bq24_print_vbus(uint32_t s)
{
	debug_log("VBUS: %s\n", bq24_vbus_name(s));
}

static void kick_timer(uint32_t unused)
{
	(void)unused;
	bq24_kick();
}

#ifdef BOARD_OTG_OFF_AT_RESET
static void otg_said(void)
{
	uint8_t off = 3, code = rd(POWER_CONFIG);

	if (code)
		debug_log("bq2429x: failed to get oconfig (%d)\n", code);
	else
		off = !(c.reg[POWER_CONFIG] & OTG);
	if (off != 1)
		debug_log("bq2429x: oconfig %d\n", off);
}
#endif

static void reset(void)
{
	uint8_t faults = 0;

	debug_log("bq2429x: reset\n");
	bq24_faults(&faults);
	bq24_set_watchdog(0);

	if (c.ok) {
		bq24_set_watchdog(1);
		bq24_kick();
		/* or the charger falls back to its defaults */
		tick_after(kick_timer, 30000, false, 0);
	}

	bq24_hiz(1);

#ifdef BOARD_OTG_OFF_AT_RESET
	otg_said();
	uint8_t code = choice(1, POWER_CONFIG, OTG, OTG, 0);
	if (code)
		debug_log("bq2429x: failed to set oconfig disable (%d)\n",
		          code);

	otg_said();
#endif
}

bool bq24_start(void)
{
	uint8_t part = 2;

	c.dev = i2c_device("bq24297");
	if (c.dev == 0xFF)
		c.ok = 0;
	else {
		bq24_part(&part);
		c.ok = part == 0 || part == 1;
		reset();
	}

	debug_log("bq2429x: %s\n", c.ok ? "OK" : "error");
	return c.ok;
}

bool bq24_ok(void)
{
	return c.ok;
}
