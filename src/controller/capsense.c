/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

/*
 * Capacitive finger tracking for the Valve Index Controller, ported from
 * Valve's firmware (the EV build of October 2023); the tables and constants
 * are Valve's. The setting "finger_type" selects the hardware.
 *
 *   type    hardware ID                      configuration
 *   5, 6    0x1108                           5_8, own trackpad-chip scan
 *   7, 8    0x1109                           5_8
 *   9, 10   0x110B, some 0x110C              9_10
 *   11, 12  0x110A, other 0x110C, 0x110D on  11_12, own grip scan
 *
 * Odd types are right hands, even ones left.
 */

/* no fused multiply-add, which rounds differently */
#pragma STDC FP_CONTRACT OFF
#include "capsense.h"
#ifdef BOARD_CAPSENSE
#include "cirque.h"
#include "config.h"
#include "debug.h"
#include "factory.h"
#include "haptics.h"
#include "inputs.h"
#include "lds.h"
#include "static_ll.h"
#include "stopwatch.h"
#include "vrc.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "capsense_types.h"

#define GRIP 32 /* electrodes around the grip */
#define PAD 10  /* electrode slots beside the trackpad, three in use */
#define SENSORS (GRIP + PAD)
#define CLUSTERS 4 /* one per grip finger and one for unused electrodes */
#define FEATURES 7 /* electrodes whose covariance with the others is tracked */
#define ONE 0x3F800000 /* 1.0f, compared as bits */

#define SCAN_BYTES 24   /* one scan step in a list for cirque.c */
#define WINDOW_SIZE 10  /* samples per window */
#define WINDOWS 3       /* chained windows per electrode */
#define RANGE_HISTORY 3 /* release captures in the range median */

/* hand fit */
#define ROW 5                   /* electrodes in a row around the grip */
#define UNITS 8                 /* six rows, the two below them, the pad's */
#define RING_ROWS 0x73800000ULL /* ring finger's 11-13 and 16-18 */
#define PINKY_ROWS 0x1FC00ULL   /* pinky's 25-31 */
#define ROW_LEAN 0.25f          /* lean from the weakest row to the mean */
#define INHIBIT 0.2f            /* pull of a more curled neighbour */
#define FULL 0.8f               /* range fraction of a closed finger */
#define PLATEAU_FLAT 0.03f      /* level change between windows on a plateau */
#define PLATEAU_HIGH 0.8f       /* envelope fraction of a closed plateau */
#define PLATEAU_LOW 0.05f       /* envelope fraction of an open plateau */
#define PLATEAU_SWING 0.15f     /* minimum envelope swing to capture */
#define PLATEAU_MS 1000         /* minimum time between captures */
#define ENVELOPE_RATE 0.00005f  /* envelope decay per scan */

/* local data store blocks */
enum {
	LDS_PAD_BASELINE = 1,
	LDS_GRIP_BASELINE = 2
};

/* clang-format off */
static const float gain_5_8[SENSORS] = {
	0.000272405334f, 0.000321646832f, 0.000205465374f, 0.000196502253f,
	0.000306560396f, 0.00030637256f, 0.0002002002f, 0.000211059523f,
	0.000333111268f, 0.000377500954f, 0.000626959256f, 0.000853970938f,
	0.00068728521f, 0.000768049154f, 0.000646412431f, 0.000600240077f,
	0.000268312317f, 0.000262674032f, 0.000162232318f, 0.000220507165f,
	0.000250375568f, 0.000204123295f, 0.000227272729f, 0.000324780762f,
	0.000193348795f, 0.000203004471f, 0.000311138778f, 0.00040716611f,
	0.000819000823f, 0.000714796304f, 8.28706397e-05f, 7.81677445e-05f,
	0.00022128789f, 6.30199138e-05f, 4.95049499e-05f, 0.0f,
	0.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 0.0f,
};

static const float gain_9_10[SENSORS] = {
	0.000272405334f, 0.000321646832f, 0.000205465374f, 0.000196502253f,
	0.000306560396f, 0.00030637256f, 0.0002002002f, 0.000211059523f,
	0.000333111268f, 0.000377500954f, 0.000626959256f, 0.000853970938f,
	0.00068728521f, 0.000768049154f, 0.000646412431f, 0.000600240077f,
	0.000268312317f, 0.000262674032f, 0.000162232318f, 0.000220507165f,
	0.000250375568f, 0.000204123295f, 0.000227272729f, 0.000324780762f,
	0.000193348795f, 0.000203004471f, 0.000311138778f, 0.00040716611f,
	0.000819000823f, 0.000714796304f, 8.28706397e-05f, 7.81677445e-05f,
	0.000465332705f, 4.91014434e-05f, 4.09014683e-05f, 0.0f,
	0.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 0.0f,
};

static const float gain_11_12[SENSORS] = {
	0.000281848916f, 0.000312793243f, 0.000210570652f, 0.000297796301f,
	0.000360230537f, 0.000207425852f, 0.000258866174f, 0.000373692077f,
	0.000820344547f, 0.00112359552f, 0.000500500493f, 0.000896860962f,
	0.000616522797f, 0.000624609645f, 0.000948766596f, 0.000381970982f,
	0.000324254215f, 0.000323310698f, 0.000335570483f, 0.000456412585f,
	0.000327654008f, 0.000492125982f, 0.000544365786f, 0.00124069478f,
	0.00119047624f, 0.000267881056f, 0.000286368857f, 0.000409500411f,
	0.000369959307f, 0.000242248061f, 0.000241196336f, 0.00019833399f,
	0.0015600624f, 5.16715772e-05f, 3.75121926e-05f, 0.0f,
	0.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 0.0f,
};

static const float initial_centroids[CLUSTERS][FEATURES] = {
	{ 0.00249999994f, 0.00499999989f, 0.00249999994f, 0.0f, 0.0f, 0.0f, 0.0f },
	{ 0.0f, 0.0f, 0.00249999994f, 0.00499999989f, 0.00249999994f, 0.0f, 0.0f },
	{ 0.0f, 0.0f, 0.0f, 0.0f, 0.00249999994f, 0.00499999989f, 0.00249999994f },
	{ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
};

static const uint8_t features[FEATURES] = { 2, 7, 12, 17, 22, 27, 30 };

static const uint8_t min_cluster_size[CLUSTERS] = { 3, 3, 2, 0 };

static const uint8_t max_cluster_keep[3] = { 5, 5, 5 };

#define RELEASE_MS 250.0f
#define NORM_MIN 0.0f
#define NORM_MAX 1.0f
#define RELEASES_MAX 3
#define CURL_FILTER_SIZE 8
#define MIN_RANGE 500
#define RANGE_DECAY_MAX 0.000132000001f
#define RANGE_DECAY_MIN 0.000264000002f
#define RANGE_DECAY_MAX_LIMIT 0.00659999996f
#define RANGE_DECAY_MIN_LIMIT 0.00659999996f
#define RANGE_GROW_MAX 0.00264000031f
#define RANGE_GROW_MIN 0.00264000031f
#define KMEANS_MOTION 0.100000001f
#define KMEANS_INTERVAL_MS 5000
#define COV_THRESHOLD 0.100000001f
#define COV_MAX_COUNT 16
#define COV_RATE_RISE 0.0250000004f
#define COV_RATE_FALL 0.00499999989f
#define CENTROID_RATE 0.100000001f
#define KMEANS_CONVERGED 0.0199999996f

static const struct {
	float a, b;
} curve[FINGERS] = { { 0.949999988f, 0.0500000007f }, { 0.949999988f, 0.0500000007f }, { 0.899999976f, 0.100000001f }, { 0.899999976f, 0.100000001f } };

static const float min_weight[FINGERS] = { 0.5f, 0.5f, 0.5f, 0.5f };

static const struct config config_5_8 = {
	.gain = gain_5_8,
	.mask = { 0x071C0000000ULL, 0x000003FF000ULL, 0x00000000C00ULL, 0x00000000180ULL },
	.watched = { 9, 21, 33 },
	.filter_n = 9,
	.kmeans = false,
	.width = { 0.075000003f, 0.075000003f, 0.0850000009f, 0.0500000007f },
	.power = { 0.349999994f, 0.349999994f, 0.349999994f, 0.349999994f },
	.release = { 0.474999994f, 0.5f, 0.474999994f },
	.full_level = 1.0f,
	.level_power = 1.0f,
	.curl_filter_n = { 1, 1, 1, 1 },
};

static const struct config config_9_10 = {
	.gain = gain_9_10,
	.mask = { 0x071C0000000ULL, 0x000003C0000ULL, 0x00000000C00ULL, 0x00000000180ULL },
	.watched = { 9, 21, 33 },
	.filter_n = 1,
	.kmeans = false,
	.width = { 0.075000003f, 0.0850000009f, 0.0850000009f, 0.0500000007f },
	.power = { 0.349999994f, 0.300000012f, 0.349999994f, 0.349999994f },
	.release = { 0.474999994f, 0.5f, 0.474999994f },
	.full_level = 500.0f,
	.level_power = 2.0f,
	.curl_filter_n = { 4, 8, 4, 8 },
};

static const struct config config_11_12 = {
	.gain = gain_11_12,
	.mask = { 0x0E700000000ULL, 0x00003800000ULL, 0x00000001800ULL, 0x00000000180ULL },
	.watched = { 8, 18, 33 },
	.filter_n = 1,
	.kmeans = true,
	.fit = true,
	.width = { 0.075000003f, 0.0850000009f, 0.0850000009f, 0.0500000007f },
	.power = { 0.349999994f, 0.300000012f, 0.349999994f, 0.349999994f },
	.release = { 0.400000006f, 0.425000012f, 0.400000006f },
	.full_level = 500.0f,
	.level_power = 2.0f,
	.curl_filter_n = { 8, 8, 8, 8 },
};

static const uint8_t pad_scan_5_6_right[2][6] = {
	{ 0x13, 0x30, 0x19, 0x1B, 0x1A, 0x18 },
	{ 0x14, 0x32, 0x1C, 0x1D, 0xFF, 0xFF },
};

static const uint8_t pad_scan_5_6_left[2][6] = {
	{ 0x13, 0x30, 0x1C, 0x1A, 0x1B, 0x19 },
	{ 0x14, 0x32, 0x17, 0x18, 0xFF, 0xFF },
};

static const uint8_t pad_scan_right[2][6] = {
	{ 0x13, 0x30, 0x1A, 0x19, 0x1B, 0x1C },
	{ 0x14, 0x32, 0x0C, 0x0D, 0xFF, 0xFF },
};

static const uint8_t pad_scan_left[2][6] = {
	{ 0x13, 0x30, 0x1A, 0x1C, 0x1B, 0x19 },
	{ 0x14, 0x32, 0x0D, 0x0C, 0xFF, 0xFF },
};

static const uint8_t grip_scan_5_10_right[8][6] = {
	{ 0x13, 0x32, 0x18, 0x19, 0x17, 0x1A },
	{ 0x13, 0x32, 0x16, 0x1B, 0x15, 0x1C },
	{ 0x13, 0x31, 0x14, 0x1D, 0x13, 0x1E },
	{ 0x13, 0x30, 0x12, 0x1F, 0x11, 0x10 },
	{ 0x13, 0x31, 0x0F, 0x0E, 0x00, 0x0D },
	{ 0x13, 0x31, 0x01, 0x0C, 0x02, 0x0B },
	{ 0x13, 0x30, 0x03, 0x0A, 0x04, 0x09 },
	{ 0x13, 0x30, 0x05, 0x08, 0x06, 0x07 },
};

static const uint8_t grip_scan_5_10_left[8][6] = {
	{ 0x13, 0x32, 0x07, 0x06, 0x08, 0x05 },
	{ 0x13, 0x32, 0x09, 0x04, 0x0A, 0x03 },
	{ 0x13, 0x31, 0x0B, 0x02, 0x0C, 0x01 },
	{ 0x13, 0x30, 0x0D, 0x00, 0x0E, 0x0F },
	{ 0x13, 0x31, 0x10, 0x11, 0x1F, 0x12 },
	{ 0x13, 0x31, 0x1E, 0x13, 0x1D, 0x14 },
	{ 0x13, 0x30, 0x1C, 0x15, 0x1B, 0x16 },
	{ 0x13, 0x30, 0x1A, 0x17, 0x19, 0x18 },
};

static const uint8_t grip_scan_11_12_right[8][6] = {
	{ 0x13, 0x30, 0x18, 0x19, 0x17, 0x1A },
	{ 0x13, 0x30, 0x16, 0x1B, 0x15, 0x1C },
	{ 0x13, 0x30, 0x14, 0x1D, 0x13, 0x1E },
	{ 0x13, 0x30, 0x12, 0x1F, 0x11, 0x10 },
	{ 0x13, 0x30, 0x0F, 0x0E, 0x00, 0x0D },
	{ 0x13, 0x30, 0x01, 0x0C, 0x02, 0x0B },
	{ 0x13, 0x30, 0x03, 0x0A, 0x04, 0x09 },
	{ 0x13, 0x30, 0x05, 0x08, 0x06, 0x07 },
};

static const uint8_t grip_scan_11_12_left[8][6] = {
	{ 0x13, 0x30, 0x07, 0x06, 0x08, 0x05 },
	{ 0x13, 0x30, 0x09, 0x04, 0x0A, 0x03 },
	{ 0x13, 0x30, 0x0B, 0x02, 0x0C, 0x01 },
	{ 0x13, 0x30, 0x0D, 0x00, 0x0E, 0x0F },
	{ 0x13, 0x30, 0x10, 0x11, 0x1F, 0x12 },
	{ 0x13, 0x30, 0x1E, 0x13, 0x1D, 0x14 },
	{ 0x13, 0x30, 0x1C, 0x15, 0x1B, 0x16 },
	{ 0x13, 0x30, 0x1A, 0x17, 0x19, 0x18 },
};

static const int16_t pad_baseline_right[8] = {
	-12185, -7427, -17661, -16774, -16643, -20756, -32573, -32573,
};

static const int16_t pad_baseline_left[8] = {
	-17972, -13748, -22557, -23173, -15292, -27219, -32573, -32573,
};

static const int16_t grip_baseline_5_10_right[32] = {
	-20359, -26991, -21884, -10402, -9121, -20967, -18458, -5628,
	-4834, -13809, -18021, -5431, -5235, -4379, -13995, -4075,
	10868, -21322, -6068, -7073, -3847, -19454, -12835, 2279,
	-4843, -14673, -10318, -4579, -9502, -7662, -12088, -11359,
};

static const int16_t grip_baseline_5_10_left[32] = {
	-20793, -27625, -24741, -8946, -9319, -21900, -21910, -4433,
	-5025, -14850, -21042, -3703, -5237, -7481, -17263, -4559,
	-10322, -21887, -7360, -6396, -3737, -21172, -11268, -4072,
	-3802, -15150, -12879, -2099, -4076, -8854, -13631, -10642,
};

static const int16_t grip_baseline_11_12_right[32] = {
	-11051, -20358, -16082, -4751, -1134, -13740, -16157, -1332,
	-2538, -14241, -14369, 676, -4072, -4075, -17644, -2473,
	-6030, -20358, -9796, -13313, -4174, -20358, -13547, -11031,
	-8142, -16220, -15732, -8509, -10352, -14661, -17383, -13579,
};

static const int16_t grip_baseline_11_12_left[32] = {
	-9867, -17662, -14764, -5094, 412, -10132, -14951, -884,
	-841, -10375, -13033, 1302, -1884, -528, -16678, -2673,
	-4744, -17329, -8147, -13844, -2815, -17480, -12218, -11729,
	-6565, -12713, -14292, -9358, -8943, -11547, -17025, -14625,
};
/* clang-format on */

/* what the type selects besides the configuration */
static const struct layout {
	const uint8_t (*pad_scan)[6], (*grip_scan)[6];
	const int16_t *pad_baseline, *grip_baseline;
	const struct config *config;
} layouts[8] = {
	/*  5 */ { pad_scan_5_6_right, grip_scan_5_10_right, pad_baseline_right,
	           grip_baseline_5_10_right, &config_5_8 },
	/*  6 */
	{ pad_scan_5_6_left, grip_scan_5_10_left, pad_baseline_left,
	  grip_baseline_5_10_left, &config_5_8 },
	/*  7 */
	{ pad_scan_right, grip_scan_5_10_right, pad_baseline_right,
	  grip_baseline_5_10_right, &config_5_8 },
	/*  8 */
	{ pad_scan_left, grip_scan_5_10_left, pad_baseline_left,
	  grip_baseline_5_10_left, &config_5_8 },
	/*  9 */
	{ pad_scan_right, grip_scan_5_10_right, pad_baseline_right,
	  grip_baseline_5_10_right, &config_9_10 },
	/* 10 */
	{ pad_scan_left, grip_scan_5_10_left, pad_baseline_left,
	  grip_baseline_5_10_left, &config_9_10 },
	/* 11 */
	{ pad_scan_right, grip_scan_11_12_right, pad_baseline_right,
	  grip_baseline_11_12_right, &config_11_12 },
	/* 12 */
	{ pad_scan_left, grip_scan_11_12_left, pad_baseline_left,
	  grip_baseline_11_12_left, &config_11_12 },
};

#define PAD_STEPS 2
#define GRIP_STEPS 8

/* the chip's measurement registers; a step fills in gain and electrodes */
static const struct tp_chip scan_setup = {
	{ 0x70, 0x0C, 0x35, 0x32 }, 0, 0, 0x92, 0, 0, 0, 0, 3
};

static uint8_t pad_list[2][4][SCAN_BYTES], grip_list[2][GRIP_STEPS][SCAN_BYTES];
static int16_t pad_raw[16], pad_baseline[16], pad_delta[16];
static int16_t grip_raw[GRIP], grip_baseline[GRIP], grip_delta[GRIP];

/* a touch zone's state */
enum {
	ZONE_NONE,
	ZONE_NEAR,
	ZONE_TOUCH
};

/* touch zones on the trackpad chip's electrodes, with their report bits */
static struct zone {
	uint8_t electrode, bit;
	float min, max, filtered;
	uint8_t settling, state;
} zones[5] = {
	{ 2, 0x08, 100000.0f, -100000.0f, 0, 10, ZONE_NONE },
	{ 0, 0x10, 100000.0f, -100000.0f, 0, 10, ZONE_NONE },
	{ 1, 0x20, 100000.0f, -100000.0f, 0, 10, ZONE_NONE },
	{ 4, 0x01, 100000.0f, -100000.0f, 0, 10, ZONE_NONE },
	{ 3, 0x40, 0, 0, 0, 10, ZONE_NONE },
};

static struct {
	float values[WINDOWS * WINDOW_SIZE];
	struct ll_node by_time[WINDOWS * WINDOW_SIZE],
		by_size[WINDOWS * WINDOW_SIZE];
	struct window w[WINDOWS];
} history_store[SENSORS];

static struct {
	float values[RANGE_HISTORY];
	struct ll_node by_time[RANGE_HISTORY], by_size[RANGE_HISTORY];
} min_store[SENSORS], max_store[SENSORS];

static struct {
	float values[8];
	struct ll_node by_time[8], by_size[8];
} curl_store[FINGERS];

static struct {
	uint8_t type;
	const struct config *config;
	volatile uint8_t pending; /* scans requested and not yet processed */
	uint8_t read_buffer, write_buffer;
	struct chip pad, grip;

	/* per electrode */
	float range_max[SENSORS], range_min[SENSORS], range[SENSORS];
	float level[SENSORS];      /* filtered level */
	float normalized[SENSORS]; /* 0 at range_min, 1 at range_max */
	struct windows history[SENSORS];
	struct window min_history[SENSORS], max_history[SENSORS];
	uint8_t releases;
	uint32_t release_time;

	/* per finger */
	struct window curl_filter[FINGERS];

	struct {
		float width, low, high;
	} hysteresis[FINGERS];

	float curl[FINGERS];
	uint8_t weight_index, weight_index_override;

	/* k-means clustering of the grip electrodes */
	float covariance[GRIP][GRIP];
	float centroid[CLUSTERS][FEATURES];
	float distance[GRIP][CLUSTERS]; /* squared */
	uint8_t cluster[GRIP];
	uint8_t feature, electrode; /* the next to work on */
	uint32_t kmeans_time;
	bool covariance_ready, assigned, kmeans_running;
	uint64_t learnt_mask[FINGERS];
	bool masks_learnt;

	bool fit;
	uint8_t settling;      /* scans until the windows are full */
	float agreed[FINGERS]; /* finger levels their rows agree on */

	struct {
		float low, high; /* level envelope */
		uint32_t time;   /* last capture */
		bool seen;
	} plateau[UNITS];

	bool debug, debug_raw, debug_norm, debug_cal;
	uint8_t debug_divider;
	bool save_baseline, enabled;
} cs;

static int32_t bits(float v)
{
	int32_t i;

	memcpy(&i, &v, 4);
	return i;
}

static float clamp01(float v)
{
	if (v < 0)
		return 0;
	return bits(v) > ONE ? 1.0f : v;
}

/* ---- scanning ---- */

static void scan_build(const struct chip *c, uint8_t *list)
{
	struct tp_chip t = scan_setup;

	t.last = (uint8_t)((t.last & 3) | 0x94);
	t.h[1] |= 8;

	for (uint8_t k = 0; k < c->steps; k++) {
		const uint8_t *s = c->scan[k];

		t.a = s[0];
		t.b = s[1];
		t.w0 = t.w1 = t.w2 = 0;

		for (uint32_t j = 0; j < 4; j++) {
			uint8_t electrode = s[2 + j];
			if (electrode >= 32)
				continue;

			t.w0 |= 1u << electrode;
			t.w1 |= (j & 1) << electrode;
			t.w2 |= (j >> 1 & 1) << electrode;
		}

		cirque_pack(&t, list + k * SCAN_BYTES, k ? 2 : 0);
	}
}

/* from cirque.c's interrupt, when a chip has answered a whole scan */
static void scan_done(uint32_t failed, void *arg)
{
	struct chip *c = arg;

	if (failed)
		c->failed = c->failed + 1;

	c->done = c->done + 1;
	if (!cs.pad.done || !cs.grip.done)
		return;

	cs.pad.done = cs.pad.done - 1;
	cs.grip.done = cs.grip.done - 1;

	if (!cs.pad.failed && !cs.grip.failed) {
		vrc_capsense();
		return;
	}

	if (cs.pad.failed)
		cs.pad.failed = cs.pad.failed - 1;
	if (cs.grip.failed)
		cs.grip.failed = cs.grip.failed - 1;

	cs.pending = cs.pending - 1;
	if (++cs.read_buffer >= 2)
		cs.read_buffer = 0;
}

static bool scan_request(struct chip *c)
{
	if (!c->steps) {
		c->done = c->done + 1;
		return true;
	}

	scan_build(c, c->list[cs.write_buffer]);
	struct cirque_req q = { c->list[cs.write_buffer], c->steps, 2,
	                        scan_done, c };
	return cirque_send(c->dev, &q);
}

void capsense_tick(void)
{
	if (!cs.enabled || cs.pending >= 2)
		return;
	if (!scan_request(&cs.pad))
		return;
	if (!scan_request(&cs.grip)) {
		cs.grip.failed = cs.grip.failed + 1;
		cs.grip.done = cs.grip.done + 1;
	}

	cs.pending = cs.pending + 1;
	if (++cs.write_buffer >= 2)
		cs.write_buffer = 0;
}

static void scan_read(struct chip *c)
{
	const uint8_t *list = c->list[cs.read_buffer];

	for (uint8_t k = 0; k < c->steps; k++)
		for (uint32_t j = 0; j < 4; j++) {
			uint8_t i = (uint8_t)(j + k * 4);
			uint16_t count;

			memcpy(&count, list + k * SCAN_BYTES + j * 2, 2);
			int16_t raw = (int16_t)~count;
			c->raw[i] = raw;

			if (cs.save_baseline)
				c->baseline[i] = raw;

			c->delta[i] = (int16_t)(raw - c->baseline[i]);
		}
}

/* ---- level, range and normalisation per electrode ---- */

static void normalize(uint32_t i, int16_t delta)
{
	windows_put(&cs.history[i], cs.config->gain[i] * (float)delta);
	float level =
		ll_mean_first(&cs.history[i].w[0].by_time, cs.config->filter_n);
	cs.level[i] = level;
	float range = cs.range_max[i] - cs.range_min[i];
	float scale = bits(range) < bits(1e-5f) ? 0 : 1.0f / range;
	float n = (level - cs.range_min[i]) * scale;
	if (NORM_MAX < n)
		n = NORM_MAX;
	else if (!(NORM_MIN <= n))
		n = NORM_MIN;

	cs.normalized[i] = n;
}

/*
 * A release shows as the newest and the oldest window steady, the one
 * between not, and the level dropped.
 */
static bool release_detected(const struct windows *b)
{
	const float *threshold = cs.config->release;
	float min[WINDOWS], max[WINDOWS], mean[WINDOWS];

	for (uint32_t i = 0; i < b->n; i++) {
		min[i] = window_min(&b->w[i]);
		max[i] = window_max(&b->w[i]);
		mean[i] = window_mean(&b->w[i]);
	}

	return max[0] - min[0] < threshold[0] &&
	       max[1] - min[1] > threshold[1] &&
	       max[2] - min[2] < threshold[2] && mean[0] < mean[2];
}

static bool usable(uint32_t i)
{
	return (cs.range_max[i] - cs.range_min[i]) / cs.config->gain[i] >=
	       (float)MIN_RANGE;
}

static uint64_t mask_bit(uint32_t electrode);

/* an electrode's unit is its row of the grip, the two below, or the index finger's */
static uint32_t unit_of(uint32_t i)
{
	if (i < GRIP)
		return i / ROW;
	return cs.config->mask[FINGERS - 1] & mask_bit(i) ? UNITS - 1 : UNITS;
}

static float unit_mean(uint32_t u, uint32_t w)
{
	float sum = 0;
	uint32_t n = 0;

	for (uint32_t i = 0; i < SENSORS; i++)
		if (unit_of(i) == u) {
			sum = sum + window_mean(&cs.history[i].w[w]);
			n++;
		}
	return sum / (float)n;
}

/* a unit held covered or bare gives its electrodes their range */
static void plateau_capture(uint32_t k)
{
	float now = unit_mean(k, 0), before = unit_mean(k, 1),
	      first = unit_mean(k, 2);
	if (!cs.plateau[k].seen || now > cs.plateau[k].high)
		cs.plateau[k].high = now;
	else
		cs.plateau[k].high +=
			(now - cs.plateau[k].high) * ENVELOPE_RATE;
	if (!cs.plateau[k].seen || now < cs.plateau[k].low)
		cs.plateau[k].low = now;
	else
		cs.plateau[k].low += (now - cs.plateau[k].low) * ENVELOPE_RATE;

	cs.plateau[k].seen = true;

	float swing = cs.plateau[k].high - cs.plateau[k].low;
	if (swing < PLATEAU_SWING || fabsf(now - before) > PLATEAU_FLAT ||
	    fabsf(before - first) > PLATEAU_FLAT ||
	    time_ms() - cs.plateau[k].time < PLATEAU_MS)
		return;

	float at = (now - cs.plateau[k].low) / swing;
	bool closed = at >= PLATEAU_HIGH;
	if (!closed && at > PLATEAU_LOW)
		return;

	cs.plateau[k].time = time_ms();
	for (uint32_t i = 0; i < SENSORS; i++) {
		if (unit_of(i) != k)
			continue;

		struct window *h = closed ? &cs.max_history[i] :
		                            &cs.min_history[i];
		window_put(h, window_mean(&cs.history[i].w[0]));

		if (closed)
			cs.range_max[i] = window_median(h);
		else
			cs.range_min[i] = window_median(h);
	}
}

/* on a release, the levels after and before it become the range */
static void range_capture(void)
{
	for (uint32_t i = 0; i < sizeof cs.config->watched; i++)
		if (!release_detected(&cs.history[cs.config->watched[i]]))
			return;
	if (cs.releases < RELEASES_MAX)
		cs.releases++;
	for (uint32_t i = 0; i < SENSORS; i++) {
		float open = window_mean(&cs.history[i].w[0]),
		      closed = window_mean(&cs.history[i].w[WINDOWS - 1]);

		window_put(&cs.min_history[i], open);
		window_put(&cs.max_history[i], closed);
		cs.range_min[i] = window_median(&cs.min_history[i]);
		cs.range_max[i] = window_median(&cs.max_history[i]);
		cs.range[i] = cs.range_max[i] - cs.range_min[i];
	}

	cs.release_time = time_ms();
}

/* between releases the range decays with motion and grows to fit the level */
static void range_adapt(void)
{
	for (uint32_t i = 0; i < SENSORS; i++) {
		float min = cs.range_min[i], max = cs.range_max[i];
		float motion = window_range(&cs.history[i].w[0]);
		float decay_max = RANGE_DECAY_MAX * motion,
		      decay_min = RANGE_DECAY_MIN * motion;
		if (!(RANGE_DECAY_MAX_LIMIT >= decay_max))
			decay_max = RANGE_DECAY_MAX_LIMIT;
		if (!(RANGE_DECAY_MIN_LIMIT >= decay_min))
			decay_min = RANGE_DECAY_MIN_LIMIT;
		if (bits(max - min) > bits(0.0025f)) {
			min = min + decay_min;
			max = max - decay_max;
		}

		float level = window_mean(&cs.history[i].w[0]);
		if (level < min)
			min = min + (level - min) * RANGE_GROW_MIN;
		if (level > max)
			max = max + (level - max) * RANGE_GROW_MAX;

		cs.range_min[i] = min;
		cs.range_max[i] = max;
	}
}

/* ---- k-means of which grip electrodes belong to which finger ---- */

static float windows_mean(const struct windows *b)
{
	float sum = 0;

	for (uint32_t i = 0; i < b->n; i++)
		sum = b->w[i].mean + sum;
	return sum / (float)b->n;
}

/* updates one feature electrode's covariance with every grip electrode */
static void covariance_update(void)
{
	uint8_t f = features[cs.feature], count = 0;
	float mean = windows_mean(&cs.history[f]), sample[GRIP];

	for (uint32_t i = 0; i < GRIP; i++) {
		float own = windows_mean(&cs.history[i]);

		sample[i] = (cs.level[f] - mean) * (cs.level[i] - own);
		if (sample[i] > COV_THRESHOLD)
			count++;
	}

	if (COV_MAX_COUNT < count)
		return;
	for (uint32_t i = 0; i < GRIP; i++) {
		float c = cs.covariance[f][i], step = sample[i] - c;

		c = c + (c < sample[i] ? COV_RATE_RISE : COV_RATE_FALL) * step;
		cs.covariance[f][i] = c;
		cs.covariance[i][f] = c;
	}

	if (FEATURES - 1 == cs.feature)
		cs.covariance_ready = true;

	cs.feature = (uint8_t)((cs.feature + 1) % FEATURES);
}

/* assignment step, the nearest centroid for one electrode */
static void kmeans_assign(void)
{
	uint8_t e = cs.electrode, best = 0;
	if (e == 0) {
		memset(cs.distance, 0, sizeof cs.distance);
		cs.assigned = false;
	}

	for (uint32_t c = 0; c < CLUSTERS; c++)
		for (uint32_t j = 0; j < FEATURES; j++) {
			float d = cs.covariance[features[j]][e] -
			          cs.centroid[c][j];

			cs.distance[e][c] = cs.distance[e][c] + d * d;
		}
	for (uint8_t c = 1; c < CLUSTERS; c++)
		if (cs.distance[e][c] < cs.distance[e][best])
			best = c;

	cs.cluster[e] = best;
	if (e == GRIP - 1)
		cs.assigned = true;

	cs.electrode = (uint8_t)((e + 1) & (GRIP - 1));
}

/* qsort order within a cluster, farthest from the neighbouring clusters first */
static int by_separation(const void *a, const void *b)
{
	uint8_t i = *(const uint8_t *)a, j = *(const uint8_t *)b;
	uint8_t c = cs.cluster[i];
	float x, y;

	if (c != cs.cluster[j]) {
		debug_log(
			"KMEANS: Error - Feature points being sorted don't have the same assignment--how did we get here?\n");
		return 0;
	}

	if (c == 1) {
		x = -(cs.distance[i][0] + cs.distance[i][2]);
		y = -(cs.distance[j][0] + cs.distance[j][2]);
	} else if (c == 0 || c == 2) {
		x = -cs.distance[i][1];
		y = -cs.distance[j][1];
	} else {
		x = cs.distance[i][c];
		y = cs.distance[j][c];
	}

	return x < y ? -1 : x > y ? 1 : 0;
}

/* each finger's cluster keeps only its best-separated electrodes */
static void kmeans_trim(void)
{
	uint8_t members[GRIP] = { 0 }, kept[GRIP];

	memset(kept, CLUSTERS - 1, sizeof kept);
	for (uint8_t c = 0; c < 3; c++) {
		uint8_t n = 0;

		for (uint8_t i = 0; i < GRIP; i++)
			if (cs.cluster[i] == c)
				members[n++] = i;

		qsort(members, n, 1, by_separation);
		if (max_cluster_keep[c] <= n)
			n = max_cluster_keep[c];
		for (uint8_t k = 0; k < n; k++)
			kept[members[k]] = c;
	}

	memcpy(cs.cluster, kept, sizeof kept);
}

/* an electrode's bit in a finger's mask */
static uint64_t mask_bit(uint32_t electrode)
{
	return 1ULL << (SENSORS - 1 - electrode);
}

/*
 * The clusters become the fingers' masks if no finger is left without an
 * electrode and the clusters are contiguous and in order along the grip.
 */
static void kmeans_apply(void)
{
	uint64_t m[FINGERS] = { 0, 0, 0, cs.config->mask[3] };
	int32_t last = -1;

	for (uint32_t i = 0; i < GRIP; i++)
		if (cs.cluster[i] < 3)
			m[cs.cluster[i]] |= mask_bit(i);
	for (uint32_t c = 0; c < 3; c++)
		if (!m[c]) {
			debug_log(
				"\nKMEANS: Zero weight detected--how did we get here?\n");
			return;
		}
	for (uint32_t i = 0; i < GRIP; i++) {
		int32_t c = cs.cluster[i];
		if (c == 3)
			continue;
		if (c < last || c - last > 1)
			return;

		last = c;
	}

	memcpy(cs.learnt_mask, m, sizeof m - 1);
	cs.masks_learnt = true;
}

/* update step, centroids move towards their clusters' means until converged */
static void kmeans_update(void)
{
	float sum[CLUSTERS][FEATURES] = { 0 }, max_move = 0;
	uint8_t size[CLUSTERS] = { 0 };

	for (uint32_t i = 0; i < GRIP; i++) {
		uint8_t c = cs.cluster[i];

		for (uint32_t j = 0; j < FEATURES; j++)
			sum[c][j] = sum[c][j] + cs.covariance[features[j]][i];

		size[c]++;
	}

	for (uint32_t c = 0; c < CLUSTERS; c++)
		for (uint32_t j = 0; j < FEATURES; j++) {
			if (!size[c])
				continue;

			float move =
				sum[c][j] / (float)size[c] - cs.centroid[c][j];
			cs.centroid[c][j] =
				cs.centroid[c][j] + CENTROID_RATE * move;
			if (fabsf(move) > max_move)
				max_move = fabsf(move);
		}
	if (!(KMEANS_CONVERGED > max_move))
		return;

	cs.kmeans_running = false;
	for (uint32_t c = 0; c < CLUSTERS; c++)
		if (size[c] < min_cluster_size[c])
			return;

	kmeans_trim();
	kmeans_apply();
}

static void kmeans_step(void)
{
	if (cs.kmeans_running) {
		for (int k = 0; k < 4; k++)
			kmeans_assign();
		if (cs.assigned)
			kmeans_update();
		return;
	}

	for (uint32_t k = 0; k < 3; k++)
		if (window_range(&cs.curl_filter[k]) >= KMEANS_MOTION) {
			covariance_update();
			return;
		}
	if (!cs.covariance_ready ||
	    time_ms() - cs.kmeans_time <= KMEANS_INTERVAL_MS)
		return;

	cs.kmeans_running = true;
	memcpy(cs.centroid, initial_centroids, sizeof cs.centroid);
	cs.covariance_ready = false;
	cs.kmeans_time = time_ms();
}

/* ---- curl per finger ---- */

/* an electrode's level counts less while it is small */
static float confidence(uint32_t i)
{
	float level = (cs.level[i] - cs.range_min[i]) / cs.config->gain[i];
	if (level < 0)
		level = 0;

	float c = powf(level / cs.config->full_level, cs.config->level_power);
	return bits(c) > ONE ? 1.0f : c;
}

static uint64_t finger_mask(uint32_t k)
{
	if (cs.fit)
		return k == 1 ? RING_ROWS :
		       k == 2 ? PINKY_ROWS :
		                cs.config->mask[k];
	return cs.masks_learnt ? cs.learnt_mask[k] : cs.config->mask[k];
}

/* a finger's level is its weakest row leaning to the rows' mean, or -1 with no rows */
static float agreed_level(uint32_t k)
{
	uint64_t mask = finger_mask(k);
	float least = 2.0f, total = 0;
	uint32_t units = 0;

	for (uint32_t u = 0; u < UNITS; u++) {
		float sum = 0;
		uint32_t n = 0;

		for (uint32_t i = 0; i < SENSORS; i++)
			if (unit_of(i) == u && mask & mask_bit(i) &&
			    usable(i)) {
				sum = sum + cs.normalized[i] * confidence(i);
				n++;
			}
		if (!n)
			continue;

		sum = sum / (float)n;
		if (sum < least)
			least = sum;

		total = total + sum;
		units++;
	}

	if (!units)
		return -1.0f;
	return least + ROW_LEAN * (total / (float)units - least);
}

static void finger_curl(uint32_t k)
{
	const struct config *cfg = cs.config;
	uint64_t mask = finger_mask(k);
	float weight = 0, sum = 0;

	if (cs.fit) {
		float beside = 0;

		sum = cs.agreed[k];
		weight = sum < 0 ? 0 : 1.0f;

		for (uint32_t j = 0; k < FINGERS - 1 && j < FINGERS - 1; j++)
			if ((j + 1 == k || j == k + 1) && cs.agreed[j] > beside)
				beside = cs.agreed[j];
		if (beside > sum)
			sum = sum - INHIBIT * (beside - sum);

		sum = sum / FULL;
		mask = 0;
	}

	for (uint32_t i = 0; mask && i < SENSORS; i++) {
		float w = mask & mask_bit(i) ? 1.0f : 0;
		float min = cs.range_min[i];
		if ((cs.range_max[i] - min) / cfg->gain[i] < (float)MIN_RANGE)
			w = 0;

		weight = weight + w;
		if (w == 0)
			continue;

		sum = sum + cs.normalized[i] * w * confidence(i);
	}

	if (min_weight[k] > weight) {
		if (k == 2)
			sum = cs.curl[1];
	} else
		sum = 1.0f / weight * sum;

	sum = clamp01(sum);

	if (cfg->curl_filter_n[k] > 1) {
		/* low-pass, more where the response curve is steep and the curl steady */
		struct window *w = &cs.curl_filter[k];
		window_put(w, sum);
		float mean = ll_mean_first(&w->by_time, cfg->curl_filter_n[k]);
		float slope =
			curve[k].b +
			curve[k].a * cfg->power[k] *
				powf(bits(sum) > bits(0.0001f) ? sum : 0.0001f,
				     cfg->power[k] - 1.0f);
		float steepness = clamp01(1.0f - (1.3f / slope - 1.3f));
		float motion = clamp01(window_range(w));
		sum = sum + clamp01(steepness * (1.0f - motion)) * (mean - sum);
	}

	float x = clamp01(sum);
	float y = powf(x, cfg->power[k]) * curve[k].a + curve[k].b * x;

	/* hysteresis, the low edge of a fixed-width band that follows the value is the output */
	if (cs.hysteresis[k].high - cs.hysteresis[k].low !=
	    cs.hysteresis[k].width)
		cs.hysteresis[k].high =
			cs.hysteresis[k].low + cs.hysteresis[k].width;
	if (cs.hysteresis[k].low > y) {
		cs.hysteresis[k].low = y;
		cs.hysteresis[k].high = y + cs.hysteresis[k].width;
	} else if (cs.hysteresis[k].high < y) {
		cs.hysteresis[k].high = y;
		cs.hysteresis[k].low = y - cs.hysteresis[k].width;
	}

	cs.curl[k] = cs.hysteresis[k].low / (1.0f - cs.hysteresis[k].width);
}

/* ---- touch zones ---- */

static void zone_update(struct zone *z, const int16_t *delta)
{
	float v = (float)delta[z->electrode];

	if (z->settling) {
		z->settling--;
		z->filtered = v;
		return;
	}

	z->filtered = z->filtered + (v - z->filtered) * 0.02f;
	if (!(z->min < z->filtered))
		z->min = z->filtered;
	if (!(z->max > z->filtered))
		z->max = z->filtered;

	float range = z->max - z->min;
	if (bits(range) < bits(1000.0f)) {
		z->state = ZONE_NONE;
		return;
	}

	/* thresholds with hysteresis, on the unfiltered value */
	int32_t x = bits(clamp01((v - z->min) / range));

	switch (z->state) {
	case ZONE_NONE:
		if (x > bits(0.5f))
			z->state = ZONE_TOUCH;
		else if (x > bits(0.08f))
			z->state = ZONE_NEAR;
		break;
	case ZONE_NEAR:
		if (x > bits(0.5f))
			z->state = ZONE_TOUCH;
		else if (x < bits(0.05f))
			z->state = ZONE_NONE;
		break;
	case ZONE_TOUCH:
		if (x < bits(0.05f))
			z->state = ZONE_NONE;
		else if (x < bits(0.45f))
			z->state = ZONE_NEAR;
		break;
	}
}

/* ---- from a scan to the report ---- */

static void debug_print(void)
{
	debug_log("Fingers Raw:\n");
	for (uint32_t i = 0; i < SENSORS; i++) {
		if (cs.debug_norm)
			debug_printf(
				"%4d",
				(uint8_t)(uint32_t)(cs.normalized[i] * 255.0f));
		else if (cs.debug_raw)
			debug_printf("%7d", i < GRIP ? grip_raw[i] :
			                               pad_raw[i - GRIP]);
		else
			debug_printf("%7d", i < GRIP ? grip_delta[i] :
			                               pad_delta[i - GRIP]);
		if ((i & 7) == 7)
			debug_printf("\n");
	}

	debug_printf("\n");
}

static void baseline_save(uint8_t block, const int16_t *baseline, uint32_t n,
                          const char *name)
{
	lds_write(block, block, 0, baseline, n);
	debug_log("Fingers (%s): Calibration saved\n", name);
}

/* out gets four curls (0 to 255), then the zones touched and the zones near */
bool capsense_report(uint8_t out[6])
{
	if (!cs.pending)
		return false;

	scan_read(&cs.pad);
	scan_read(&cs.grip);

	if (++cs.read_buffer >= 2)
		cs.read_buffer = 0;

	/* the electrodes beside the trackpad start at that chip's fourth */
	for (uint32_t i = 0; i < PAD; i++)
		normalize(GRIP + i, pad_delta[3 + i]);
	if (cs.fit)
		cs.agreed[3] = agreed_level(3);

	finger_curl(3);
	for (uint32_t i = 0; i < sizeof zones / sizeof *zones; i++)
		zone_update(&zones[i], pad_delta);

	for (uint32_t i = 0; i < GRIP; i++)
		normalize(i, grip_delta[i]);
	if ((float)(time_ms() - cs.release_time) > RELEASE_MS)
		range_capture();
	if (cs.settling)
		cs.settling--;
	else if (cs.fit)
		for (uint32_t u = 0; u < UNITS; u++)
			plateau_capture(u);

	range_adapt();
	if (cs.config->kmeans && !cs.fit)
		kmeans_step();
	for (uint32_t k = 0; cs.fit && k < FINGERS - 1; k++)
		cs.agreed[k] = agreed_level(k);
	for (uint32_t k = 0; k < FINGERS; k++)
		finger_curl(k);

	out[4] = out[5] = 0;
	for (uint32_t i = 0; i < sizeof zones / sizeof *zones; i++)
		if (zones[i].state == ZONE_TOUCH)
			out[4] |= zones[i].bit;
		else if (zones[i].state == ZONE_NEAR)
			out[5] |= zones[i].bit;
	for (uint32_t k = 0; k < FINGERS; k++)
		out[k] = (uint8_t)(uint32_t)(cs.curl[k] * 255.0f);

	factory_capsense(grip_raw, GRIP, pad_raw, PAD);

	if ((cs.debug_raw || cs.debug_norm || cs.debug_cal) &&
	    ++cs.debug_divider > 30) {
		cs.debug_divider = 0;
		debug_print();
	}

	if (cs.debug)
		debug_log("Fingers: %i %i %i %i\n", out[0], out[1], out[2],
		          out[3]);
	if (cs.save_baseline) {
		cs.save_baseline = false;
		baseline_save(LDS_PAD_BASELINE, pad_baseline, cs.pad.steps * 8u,
		              "pad");
		baseline_save(LDS_GRIP_BASELINE, grip_baseline,
		              cs.grip.steps * 8u, "grip");
		vrc_song(SONG_SAVED);
	}

	cs.pending = cs.pending - 1;
	return true;
}

/* ---- start ---- */

static void baseline_load(uint8_t block, int16_t *baseline,
                          const int16_t *usual, uint32_t n, const char *name)
{
	if (lds_read(block, block, 0, baseline, n))
		return;

	debug_log("Fingers (%s): default cal\n", name);
	memcpy(baseline, usual, n);
}

static void filters_init(void)
{
	for (uint32_t i = 0; i < SENSORS; i++) {
		windows_init(&cs.history[i], history_store[i].values,
		             history_store[i].w, history_store[i].by_time,
		             history_store[i].by_size, WINDOW_SIZE, WINDOWS);
		window_init(&cs.max_history[i], max_store[i].values,
		            max_store[i].by_time, max_store[i].by_size,
		            RANGE_HISTORY);
		window_init(&cs.min_history[i], min_store[i].values,
		            min_store[i].by_time, min_store[i].by_size,
		            RANGE_HISTORY);

		for (uint32_t k = 0; k < RANGE_HISTORY; k++) {
			cs.max_history[i].values[k] = 1.0f;
			cs.min_history[i].values[k] = 0;
		}
	}

	for (uint32_t k = 0; k < FINGERS; k++) {
		window_init(&cs.curl_filter[k], curl_store[k].values,
		            curl_store[k].by_time, curl_store[k].by_size,
		            CURL_FILTER_SIZE);
		cs.curl[k] = 0;
		cs.hysteresis[k].width = cs.config->width[k];
	}

	cs.release_time = time_ms();
}

bool capsense_start(void)
{
	memset(&cs, 0, sizeof cs);
	cs.type = (uint8_t)config_int("finger_type", 0);
	uint8_t pad_spi = (uint8_t)board_place(F_CAPSENSE_PAD),
		grip_spi = (uint8_t)board_place(F_CAPSENSE_GRIP);

	if (!cs.type || pad_spi == 0xFF || grip_spi == 0xFF)
		return false;

	cs.pad.dev = cirque_start(pad_spi);
	cs.grip.dev = cirque_start(grip_spi);
	if (cs.pad.dev == 0xFF || cs.grip.dev == 0xFF)
		return false;
	for (uint32_t k = 0; k < 2; k++) {
		cs.pad.list[k] = pad_list[k][0];
		cs.grip.list[k] = grip_list[k][0];
	}

	cs.pad.raw = pad_raw;
	cs.pad.baseline = pad_baseline;
	cs.pad.delta = pad_delta;
	cs.grip.raw = grip_raw;
	cs.grip.baseline = grip_baseline;
	cs.grip.delta = grip_delta;

	for (uint32_t i = 0; i < SENSORS; i++) {
		cs.range_max[i] = 0.6f;
		cs.range_min[i] = 0.4f;
		cs.range[i] = 0.5f;
	}

	if (cs.type < 5 || cs.type > 12)
		return false;

	const struct layout *l = &layouts[cs.type - 5];
	cs.config = l->config;
	cs.pad.scan = l->pad_scan;
	cs.pad.steps = PAD_STEPS;
	cs.grip.scan = l->grip_scan;
	cs.grip.steps = GRIP_STEPS;

	if (config_has("finger_weight_idx_override")) {
		/* every configuration has one set of masks, so only 0 is valid */
		cs.weight_index_override =
			(uint8_t)config_int("finger_weight_idx_override", 0xFF);
		if (cs.weight_index_override < 1) {
			cs.weight_index = cs.weight_index_override;
			debug_log(
				"[fingers] using weight config index override: %d\n",
				cs.weight_index_override);
		} else
			debug_log(
				"[fingers] error: invalid weight config index override: %d\n",
				cs.weight_index_override);
	} else
		cs.weight_index_override = 0xFF;

	baseline_load(LDS_PAD_BASELINE, pad_baseline, l->pad_baseline,
	              cs.pad.steps * 8u, "pad");
	baseline_load(LDS_GRIP_BASELINE, grip_baseline, l->grip_baseline,
	              cs.grip.steps * 8u, "grip");
	filters_init();
	cs.fit = cs.config->fit && config_int("finger_fit", 1) != 0;
	cs.settling = WINDOWS * WINDOW_SIZE;
	cs.enabled = true;

	return true;
}

void capsense_save(void)
{
	cs.save_baseline = true;
}

void capsense_command(const char *what)
{
	if (!strcmp(what, "debug"))
		cs.debug = !cs.debug;
	else if (!strcmp(what, "debug_raw"))
		cs.debug_raw = !cs.debug_raw;
	else if (!strcmp(what, "debug_norm"))
		cs.debug_norm = !cs.debug_norm;
	else if (!strcmp(what, "debug_cal"))
		cs.debug_cal = !cs.debug_cal;
	else if (!strcmp(what, "save_cal")) {
		debug_log("Trackpad: saving calibrations\n");
		cs.save_baseline = true;
	} else if (!strcmp(what, "clear_cal")) {
		lds_erase(LDS_PAD_BASELINE, LDS_PAD_BASELINE);
		lds_erase(LDS_GRIP_BASELINE, LDS_GRIP_BASELINE);
		debug_log("Fingers: calibrations erased\n");
	}
}
#endif
