/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "watchman_task.h"
#include "hardware.h"
#include "led.h"
#include "battery.h"
#include "battery_ti.h"
#include "clock.h"
#include "config.h"
#include "debug.h"
#include "eventlog.h"
#include "flash.h"
#include "fpga.h"
#include "haptics.h"
#include "imu.h"
#include "led_policy.h"
#include "lep.h"
#include "pairing.h"
#include "radio.h"
#include "shell.h"
#include "ticks.h"
#include "update.h"
#include "usb_manager.h"
#include "msg_router.h"
#include "watchman.h"
#include "vrc.h"
#include <string.h>

static void watchman_task(void *arg)
{
	(void)arg;
	TASK_TAG_SELF();
	hardware_init();
	flash_start();
	watchman_prepare();
	log_start(); /* before the haptics */
	log_restart(0);
	battery_check_start();
	haptics_start();

	if (!usb_power())
		/* too early on this board, the FPGA's pin isn't there yet */
		haptics_song(SONG_ON);

	fpga_start();
	led_drivers_start();
	ticks_start();
	led_changed(); /* the LED needs the ticks */
	led_poll();

	if (!usb_power() && !haptics_started()) {
		vTaskDelay(1 + 1);
		haptics_song(SONG_ON);
	}

	/* after the power-on song, which a wait for a crystal would hold up */
	clock_init_final();
	battery_start();
	update_apply();
	radio_start();
	lep_start();
	imu_start();
	bool hmd = !strcmp(config_text("mode"), "hmd");
	/* a tracker is a "controller" */
	debug_log("Mode: %s\n", hmd ? "HMD" : "CONTROLLER");
	imu_mode(hmd);
	msg_route_listen(radio_route_event, ROUTE_CHANGED);
	vrc_start();
	msg_router_start();
	usb_init();
	battery_ti_usb_ready();
	shell_start(); /* after the USB start */
	pairing_start();

	for (;;) {
		watchman_handle(); /* waits up to 1 ms */
		lep_poll();
		led_poll();
	}
}

TaskHandle_t watchman_task_start(void)
{
	static StaticTask_t tcb;
	static StackType_t stack[384];

	return xTaskCreateStatic(watchman_task, "watchman", 384, NULL, 12,
	                         stack, &tcb);
}
