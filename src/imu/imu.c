/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "imu.h"
#include "imu_task.h"
#include "board_def.h"
#include "listener.h"
#include "config.h"
#include "debug.h"
#include "device.h"
#include "fault.h"
#include "fpga_clock.h"
#include "fpga_time.h"
#include "pins.h"
#include "power.h"
#include "schedule.h"
#include "spi.h"
#include "usb_manager.h"
#include "msg_router.h"
#include "imu_driver.h"
#include "imu_bmi160.h"
#include "imu_lsm6d.h"
#include "imu_invensense.h"
#include "watchman.h"
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "event_groups.h"
#include "imu_types.h"

int imu_spi(uint8_t dev, void *in, const void *out, uint32_t n)
{
	const struct spi_part tx[2] = { { out, n }, { 0, 0 } },
			      rx[2] = { { in, n }, { 0, 0 } };
	return !spi_transfer(dev, rx, tx);
}

static const struct imu_driver *const drivers[] = { BOARD_IMU_DRIVERS };
static const struct imu_driver *driver = &imu_invensense;

static __attribute__((noinline)) void driver_pick(void)
{
	const char *name = config_text("imu_driver");

	for (unsigned i = 0; i < sizeof drivers / sizeof *drivers; i++) {
		if (strcasecmp(name, drivers[i]->name))
			continue;

		driver = drivers[i];
		debug_log("IMU driver: %s\n", driver->name);
		return;
	}

	driver = &imu_invensense;
	debug_log("IMU default selected: %s\n", driver->name);
}

/* each report has the last three samples, the newest in the place of the oldest */
static struct __attribute__((packed)) {
	uint8_t id;

	struct __attribute__((packed)) {
		int16_t accel[3], gyro[3];
		uint32_t time;
		uint8_t count;
	} s[3];
} report __attribute__((aligned(4)));

static uint8_t place, counter;
static uint32_t
	timestamp; /* asked of the FPGA at each interrupt, for the next sample */

static void send(const struct imu_sample *s)
{
	report.id = WM_MOTION;
	memcpy(report.s[place].accel, s->accel, 6);
	memcpy(report.s[place].gyro, s->gyro, 6);
	report.s[place].time = timestamp;
	report.s[place].count = counter++;

	if (msg_route() == ROUTE_RADIO)
		msg_send(MSG_MOTION, &report.s[place], sizeof report.s[place]);
	else
		msg_send(MSG_MOTION, &report, sizeof report);
	if (++place == 3)
		place = 0;
}

static void imu_route_event(uint32_t e)
{
	FAIL_IF(e != 1);
	if (msg_route() == ROUTE_NONE)
		counter = place = 0;
}

/* told 1 when the sensor sees motion while waiting for it */
static int32_t motion_list = -1;

bool imu_listen(void (*f)(uint32_t), uint32_t events)
{
	vTaskSuspendAll();
	if (motion_list == -1)
		motion_list = listener_new();

	xTaskResumeAll();
	return listener_add(motion_list, f, events);
}

enum {
	SUSPEND = 1,
	RESUME = 4,
	INTERRUPT = 8,
	SETTINGS = 0x10,
	TIME = 0x20
};

/* event bits */
enum {
	STARTED = 2,
	SUSPENDED = 4,
	RESUMED = 8
};

static QueueHandle_t queue;
static EventGroupHandle_t events;
static struct imu_settings current;

uint32_t imu_rate(void)
{
	return current.rate;
}

uint32_t imu_accel_scale(void)
{
	return current.accel;
}

uint32_t imu_gyro_scale(void)
{
	return current.gyro;
}

uint8_t imu_accel_code(void)
{
	return current.accel_code;
}

uint8_t imu_gyro_code(void)
{
	return current.gyro_code;
}

static volatile bool suspended = true;

bool imu_suspended(void)
{
	return suspended;
}

static volatile bool wom, wom_active; /* asked for; switched on */
/* the setting imu_motion_threshold changes nothing, as it is read too early */
static const uint32_t motion_threshold = 15;
static float motion_rate;

/* what is asked for; the motion task then copies it to current, for the sensor */
static struct {
	uint32_t gyro, accel, rate, threshold;
	float motion_rate;
} wanted = { 2000, 8, 250, 15, 62.5f };

static volatile bool
	started; /* the task is there, only then are settings taken */
static int32_t guesses = 0xFF; /* timestamps guessed since the last real one */

bool imu_set_motion_rate(uint32_t hz);
bool imu_set_motion_threshold(uint32_t mg);

static void take_wanted(void)
{
	current.rate = wanted.rate;
	current.gyro = wanted.gyro;
	current.accel = wanted.accel;
	driver->stop();
	driver->configure(&current);
	guesses = 0xFF;
	driver->after_configure();
}

static void resume(void)
{
	if (!suspended)
		return;

	debug_log("IMU: resume\n");
	if (wom) {
		debug_log("IMU: WOM disabled\n");
		wom_active = false;
		driver->wom_off();
		driver->clear();
	}

	driver->sleep(false);
	debug_log("IMU: %d Hz  %d dps  %d G\n", (int)current.rate,
	          (int)current.gyro, (int)current.accel);
	take_wanted();
	pin_irq_on(PIN_IMU);
	driver->start();
	suspended = false;
}

static void suspend(void)
{
	if (suspended)
		return;

	debug_log("IMU: suspend\n");
	pin_irq_off(PIN_IMU);
	driver->stop();

	if (wom) {
		debug_log("IMU: WOM enabled\n");
		driver->wom_on(motion_threshold, motion_rate);
		vTaskDelay((uint8_t)(2000.0f / motion_rate) + 1);
		driver->clear();
		pin_irq_on(PIN_IMU);
		wom_active = true;
	} else {
		driver->sleep(true);
		driver->clear();
	}

	suspended = true;
}

void imu_begin(void)
{
	if (motion_list == -1)
		motion_list = listener_new();

	driver_pick();
	driver->reset();
	current.rate = config_int("imu_rate", 250);
	current.gyro = config_int("imu_gyro_scale", 2000);
	current.accel = config_int("imu_accel_scale", 8);
	motion_rate = config_float("imu_motion_rate", 62.5f);
	uint32_t threshold = config_int("imu_motion_threshold", 15);
	/* failure goes unnoticed */
	driver->init(&current);
	driver->configure(&current);
	/* neither is taken, started is still false */
	imu_set_motion_threshold(threshold);
	imu_set_motion_rate((uint32_t)motion_rate);
	wanted.gyro = current.gyro;
	wanted.accel = current.accel;
	wanted.rate = current.rate;
	wanted.threshold = motion_threshold;
	wanted.motion_rate = motion_rate;
	msg_route_listen(imu_route_event, ROUTE_CHANGED);
	driver->stop();
	xEventGroupSetBits(events, STARTED);
}

/* Lying still means nothing pushed or turned it for a while. */
#define STILL_MS 300
#define TURN_DPS 20

static int32_t usual[3]; /* acceleration, times 32 */
static volatile uint32_t moved_at;

static void still_sample(const struct imu_sample *s)
{
	if (!imu_accel_scale() || !imu_gyro_scale())
		return;

	int32_t push = 0x7FFF / (int32_t)imu_accel_scale() / 16,
		turn = 0x7FFF * TURN_DPS / (int32_t)imu_gyro_scale();
	for (int i = 0; i < 3; i++) {
		int32_t off = s->accel[i] - usual[i] / 32;

		usual[i] += off;

		if (abs(off) > push || abs(s->gyro[i]) > turn)
			moved_at = xTaskGetTickCount();
	}
}

bool imu_still(void)
{
	return xTaskGetTickCount() - moved_at > STILL_MS;
}

void imu_step(void)
{
	/* static, as a driver may leave the temperature as it was */
	static struct imu_sample s;
	struct msg m;

	if (xQueueReceive(queue, &m, portMAX_DELAY) != pdTRUE)
		return;
	switch (m.type) {
	case SUSPEND:
		suspend();
		xEventGroupSetBits(events, SUSPENDED);
		break;
	case RESUME:
		resume();
		xEventGroupSetBits(events, RESUMED);
		break;
	case INTERRUPT:
		if (wom_active) {
			listener_post(motion_list, IMU_MOVED);
			driver->clear();
			break;
		}

		if (!fpga_ask_time() && guesses < 3) {
			timestamp += 48000000 / current.rate;
			guesses++;
		}

		driver->read(&s);
		if (!suspended)
			send(&s);

		schedule_motion(&s);
		still_sample(&s);
		break;
	case SETTINGS: /* another rate or range, even while suspended */
		if (wanted.rate != current.rate ||
		    wanted.gyro != current.gyro ||
		    wanted.accel != current.accel)
			take_wanted();
		break;
	case TIME:
		timestamp = m.arg;
		fpga_time(m.arg);
		guesses = 0;
		break;
	default:
		ASSERT_FAILED();
	}
}

void imu_isr(uint8_t pin __attribute__((unused)))
{
	struct msg m = { .type = INTERRUPT };
	BaseType_t wake = pdFALSE;

	fpga_clock_mark();
	xQueueSendFromISR(queue, &m, &wake);
	portYIELD_FROM_ISR(wake);
}

void imu_time(uint32_t t) /* from the interrupt */
{
	struct msg m = { .type = TIME, .arg = t };
	BaseType_t wake = pdFALSE;

	if (!queue)
		return;

	xQueueSendFromISR(queue, &m, &wake);
	portYIELD_FROM_ISR(wake);
}

static TaskHandle_t task;

static void ask(uint8_t type, uint32_t done)
{
	struct msg m = { .type = type };

	FAIL_IF(__get_IPSR());

	if (!queue)
		return;

	FAIL_IF(xQueueSend(queue, &m, 0) != pdTRUE);
	/* the task would wait for itself */
	FAIL_IF(xTaskGetCurrentTaskHandle() == task);
	xEventGroupWaitBits(events, done, pdTRUE, pdFALSE, portMAX_DELAY);
}

void imu_resume(void)
{
	ask(RESUME, RESUMED);
}

void imu_suspend(bool wake_on_motion)
{
	wom = wake_on_motion;
	pin_wake(PIN_IMU, wake_on_motion);
	ask(SUSPEND, SUSPENDED);
}

void imu_print(void)
{
	debug_log("IMU: ");
	if (!suspended)
		debug_log("running %d Hz  %d dps  %d G", (int)current.rate,
		          (int)current.gyro, (int)current.accel);
	else
		debug_log(wom_active ? "WOM" : "suspended");

	debug_log("\n");
}

void imu_start(void)
{
	static StaticQueue_t q;
	static uint8_t space[20 * sizeof(struct msg)];
	static StaticEventGroup_t e;

	events = xEventGroupCreateStatic(&e);
	queue = xQueueCreateStatic(20, sizeof(struct msg), space, &q);
	task = imu_task_start();
	pin_irq_setup(PIN_IMU, imu_isr);
	xEventGroupWaitBits(events, STARTED, pdTRUE, pdFALSE, portMAX_DELAY);
	started = true;
}

static bool settings_changed(void)
{
	struct msg m = { .type = SETTINGS };

	FAIL_IF(__get_IPSR());
	FAIL_IF(xQueueSend(queue, &m, 0) != pdTRUE);

	return true;
}

__attribute__((noinline)) bool imu_set_rate(uint32_t hz)
{
	if (!started)
		return false;

	taskENTER_CRITICAL();
	wanted.rate = hz;
	taskEXIT_CRITICAL();

	return settings_changed();
}

__attribute__((noinline)) bool imu_set_gyro_scale(uint32_t dps)
{
	if (!started)
		return false;

	taskENTER_CRITICAL();
	wanted.gyro = dps;
	taskEXIT_CRITICAL();

	return settings_changed();
}

__attribute__((noinline)) bool imu_set_accel_scale(uint32_t g)
{
	if (!started)
		return false;

	taskENTER_CRITICAL();
	wanted.accel = g;
	taskEXIT_CRITICAL();

	return settings_changed();
}

__attribute__((noinline)) bool imu_set_motion_rate(uint32_t hz)
{
	if (!started)
		return false;

	taskENTER_CRITICAL();
	wanted.motion_rate = (float)hz;
	taskEXIT_CRITICAL();

	return settings_changed();
}

__attribute__((noinline)) bool imu_set_motion_threshold(uint32_t mg)
{
	if (!started)
		return false;
	if (mg > 0x3FC) {
		debug_log("IMU: invalid motion_threshold %d mg\n", (int)mg);
		return false;
	}

	taskENTER_CRITICAL();
	wanted.threshold = (mg >> 2) & 0xFF;
	taskEXIT_CRITICAL();

	return settings_changed();
}

void imu_mode(uint32_t mode)
{
	uint32_t rate, gyro, accel;

	if (mode == 0) {
		rate = config_int("imu_rate", 250);
		gyro = config_int("imu_gyro_scale", 2000);
		accel = config_int("imu_accel_scale", 8);
	} else if (mode == 1) {
		rate = config_int("imu_rate", 1000);
		gyro = config_int("imu_gyro_scale", 500);
		accel = config_int("imu_accel_scale", 4);
	} else
		return;

	imu_set_rate(rate);
	imu_set_gyro_scale(gyro);
	imu_set_accel_scale(accel);
}
