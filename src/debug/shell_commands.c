/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "shell_commands.h"
#include "capsense.h"
#include "flash_regions.h"
#include "debug_text.h"
#include "hid_debug.h"
#include "stopwatch.h"
#include "board_id.h"
#include "rtos.h"
#include "battery.h"
#include "mp2667.h"
#include "battery_ti.h"
#include "config.h"
#include "debug.h"
#include "fpga_driver.h"
#include "fpga.h"
#include "haptics.h"
#include "imu.h"
#include "led.h"
#include "lep.h"
#include "wdt_task.h"
#include "pins.h"
#include "power.h"
#include "radio.h"
#include "radio_test.h"
#include "recovery.h"
#include "schedule.h"
#include "schedule_beams.h"
#include "ticks.h"
#include "trackpad.h"
#include "usb_manager.h"
#include "identity.h"
#include "msg_router.h"
#include "watchman.h"
#include "userdata.h"
#include "vrc.h"
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "event_groups.h"
#include "uart.h"
#include "nrf52.h"

static bool same(const char *a, const char *b)
{
	return !strcmp(a, b);
}

static char lower(char c)
{
	return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

static bool alike(const char *a, const char *b)
{
	while (*a && lower(*a) == lower(*b)) {
		a++;
		b++;
	}

	return lower(*a) == lower(*b);
}

static void help(int argc, char **argv);

const char *built(void)
{
	static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec",
			  d[] = __DATE__, t[] = __TIME__;
	static char s[20];
	int m = 0;
	while (m < 11 && memcmp(d, months + 3 * m, 3))
		m++;

	memcpy(s, d + 7, 4);
	s[4] = s[7] = '-';
	s[5] = (char)('0' + (m + 1) / 10);
	s[6] = (char)('0' + (m + 1) % 10);
	s[8] = d[4] == ' ' ? '0' : d[4];
	s[9] = d[5];
	s[10] = ' ';
	memcpy(s + 11, t, 8);

	return s;
}

static void info(int argc, char **argv)
{
	uint32_t v = identity_firmware_version();

	(void)argc;
	(void)argv;
	debug_log("S/N: %s\n", (const char *)identity_serial);
	debug_log("HWID: 0x%x (%s)\n", (unsigned)identity_hwid(),
	          board_product());
	debug_log("App ver: 0x%x %d / %s git: %s\n", (unsigned)v, (int)v,
	          built(), "borealis");
	debug_log("Radio ver: 0x%x %d\n", (unsigned)radio_version(),
	          (int)radio_version());
	debug_log("FPGA ver: 0x%x %d\n", fpga_version(), fpga_version());
}

static const char gpio_level[] =
	"Args:\n <addr> (eg PA21)\n <level> (high/low or h/l)\n";
static const char gpio_get[] = "Args:\n <addr> (eg PA21)\n";
static const char gpio_dir[] =
	"Args:\n <addr> (eg PA21)\n <dir>\n\tin   - Input\n\tout  - Output\n";

static uint8_t pin_arg(int argc, char **argv, int needs, const char *usage)
{
	uint8_t i = argc >= needs ? pin_find(argv[1]) : PIN_NONE;
	if (i == PIN_NONE) {
		debug_log("Argument Input error\n");
		debug_log("%s", usage);
	}

	return i;
}

static void set_gpio_level(int argc, char **argv)
{
	uint8_t i = pin_arg(argc, argv, 3, gpio_level);
	if (i == PIN_NONE)
		return;

	bool high = alike(argv[2], "high") || alike(argv[2], "h");
	pin_set_level(i, high);
	debug_log("Pin %s (ID# %i) to %s\n", argv[1], i, high ? "high" : "low");
}

static void get_gpio_level(int argc, char **argv)
{
	uint8_t i = pin_arg(argc, argv, 2, gpio_get);
	if (i != PIN_NONE)
		debug_log("Pin %s (ID# %i) was %s\n", argv[1], i,
		          pin_is_high(i) ? "high" : "low");
}

static void set_gpio_dir(int argc, char **argv)
{
	uint8_t i = pin_arg(argc, argv, 3, gpio_dir);
	if (i == PIN_NONE)
		return;

	bool output = !alike(argv[2], "in");
	pin_set_dir(i, output);
	debug_log("Pin %s (ID# %i) to %s\n", argv[1], i,
	          output ? "output" : "input");
}

static void usb(int argc, char **argv)
{
	if (argc < 2)
		debug_printf("USB [start | stop]\n");
	else if (same(argv[1], "start"))
		usb_start();
	else if (same(argv[1], "stop"))
		usb_stop();
}

static void wdt(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	wdt_petting = !wdt_petting;
	debug_log("WDT pet %s\n", wdt_petting ? "enabled" : "disabled");
}

static void reset(int argc, char **argv)
{
	reset_chip(argc > 1 && same(argv[1], "host") ? RESTART_ASKED :
	                                               RESTART_CONSOLE);
}

static void shutdown(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	power_request(POWER_OFF);
}

static void nothing(int argc, char **argv)
{
	(void)argc;
	(void)argv;
}

static void spi(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	debug_log("SPI shell disabled\n");
}

static void sob(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	debug_log("SOB shell disabled\n");
}

static void battery_cmd(int argc, char **argv)
{
	battery_ti_console(argc, argv);
}

static void config(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	config_print();
}

static uint32_t number(const char *p, unsigned base);

static void user_flash(int argc, char **argv)
{
	if (argc < 2 || !same(argv[1], "erase"))
		return;

	identity_signature_erase();
	debug_log(" *** ERASED USER FLASH SPACE! ***\n");
}

static void watchman(int argc, char **argv)
{
	static const char usage[] = "watchman [resume | suspend]\n";

	if (argc < 2)
		debug_printf("%s", usage);
	else if (alike(argv[1], "resume")) {
		debug_printf("Watchman: resume (%s)\n", "Controller");
		watchman_tell(true);
	} else if (alike(argv[1], "suspend")) {
		debug_printf("Watchman: suspend\n");
		watchman_tell(false);
	} else
		debug_printf("%s", usage);
}

static void schedule_beams(int argc, char **argv)
{
	if (argc >= 3 && same(argv[2], "off"))
		schedule_beams_set(BEAMS_OFF);
	else if (argc >= 3 && same(argv[2], "on"))
		schedule_beams_set(BEAMS_ON);
	else if (argc >= 3 && same(argv[2], "test"))
		schedule_beams_set(BEAMS_TEST);
	else
		schedule_beams_print();
}

static void schedule(int argc, char **argv)
{
	if (argc >= 2 && same(argv[1], "disable"))
		schedule_set(0);
	else if (argc >= 2 && same(argv[1], "enable"))
		schedule_set(1);
	else if (argc >= 2 && same(argv[1], "stats"))
		schedule_print();
	else if (argc == 4 && same(argv[1], "apply")) {
		uint32_t seconds = number(argv[2], 10),
			 awake = number(argv[3], 16);
		debug_log("SS: seconds: %d mask: 0x%08x\n", (int)seconds,
		          (unsigned)awake);
		schedule_apply(seconds, awake);
	} else if (argc >= 2 && same(argv[1], "beams"))
		schedule_beams(argc, argv);
	else
		debug_log(
			"schedule\nschedule disable\nschedule enable\nschedule apply <seconds> <32b sensor mask, base16>\nschedule beams [off | on | test]\n");
}

static const char imu_help[] =
	"imu suspend   turn off imu\nimu wom       turn off imu but enable wake-on-motion\nimu resume    turn on imu\n";

static void imu(int argc, char **argv)
{
	if (argc < 2)
		imu_print();
	else if (same(argv[1], "suspend"))
		imu_suspend(false);
	else if (same(argv[1], "wom"))
		imu_suspend(true);
	else if (same(argv[1], "resume"))
		imu_resume();
	else
		debug_log("%s", imu_help);
}

static uint32_t decimal(const char *p)
{
	uint32_t v = 0;

	for (; *p >= '0' && *p <= '9'; p++)
		v = v * 10 + (uint32_t)(*p - '0');
	return v;
}

static void haptics(int argc, char **argv)
{
	if (argc == 2)
		haptics_song((uint8_t)decimal(argv[1]));
	else if (argc == 4)
		haptics_pulse(decimal(argv[1]), decimal(argv[2]),
		              decimal(argv[3]), 0xFFFF);
}

static void fpga(int argc, char **argv)
{
	if (argc >= 2 && same(argv[1], "resume")) {
		debug_printf("FPGA resume\n");
		fpga_resume();
	} else if (argc >= 2 && same(argv[1], "suspend")) {
		debug_printf("FPGA suspend\n");
		fpga_suspend();
	} else
		debug_printf("fpga suspend\nfpga resume\n");
}

#ifdef BOARD_CAPSENSE
static const char fingers_help[] =
	"fingers [ debug | debug_raw | debug_norm | debug_cal | save_cal | clear_cal ]\n";

static void fingers(int argc, char **argv)
{
	if (argc < 2)
		debug_printf("%s", fingers_help);
	else
		capsense_command(argv[1]);
}
#endif

#ifdef BOARD_TRACKPAD
static const char trackpad_help[] =
	"trackpad [ debug | debug_raw | save_cal | clear_cal ]\n";

static void trackpad(int argc, char **argv)
{
	if (argc < 2)
		debug_printf("%s", trackpad_help);
	else
		trackpad_command(argv[1]);
}
#endif

static void lep(int argc, char **argv)
{
	if (argc >= 2 && same(argv[1], "suspend")) {
		debug_log("LEP: suspend\n");
		lep_suspend();
	} else if (argc >= 2 && same(argv[1], "resume")) {
		debug_log("LEP: resume\n");
		lep_resume();
	} else
		lep_print();
}

static const char radio_help[] =
	"radio cmd list:\n\tdtm\n\trx\n\ttx\n\tcw\n\trssi\n\tburst\n\tstop\n\treset\n\tpair\n\tconnect\n\tdisconnect\n"
	"\tsuspend\n\tresume\n\tdtmstart\n\tstats\n";

static uint32_t number(const char *p, unsigned base)
{
	uint32_t v = 0;
	bool minus = false;

	if (!p)
		return 0;
	while (*p == ' ')
		p++;
	if (*p == '-') {
		minus = true;
		p++;
	} else if (*p == '+')
		p++;
	if (base == 16 && p[0] == '0' && (p[1] | 32) == 'x')
		p += 2;
	for (;; p++) {
		unsigned d = *p >= '0' && *p <= '9' ?
		                     (unsigned)(*p - '0') :
		             (*p | 32) >= 'a' && (*p | 32) <= 'z' ?
		                     (unsigned)((*p | 32) - 'a' + 10) :
		                     99;
		if (d >= base)
			break;

		v = v * base + d;
	}

	return minus ? 0u - v : v;
}

static void radio_result(uint8_t what, const uint8_t *d)
{
	uint32_t a, b;
	uint16_t w;

	memcpy(&a, d, 4);
	memcpy(&b, d + 4, 4);

	if (what == NRF_TEST_RECEIVE)
		debug_log("RX: %d valid %d invalid\n", (int)a, (int)b);
	else if (what == NRF_TEST_SEND)
		debug_log("TX: %d sent %d !acked\n", (int)a, (int)b);
	else if (what == NRF_DTM_COMMAND) {
		memcpy(&w, d + 1, 2);
		debug_log("DTM cmd resp-%i=0x%x\n", d[0], w);
	} else if (what == NRF_TEST_SIGNAL) {
		memcpy(&w, d, 2);
		debug_log("RSSI: %d samples %d avg %d peak\n", w, d[3], d[2]);
	} else if (what == NRF_TEST_STOP)
		radio_test_ready();
}

/* what "radio" can do */
enum {
	R_DTM = 0,
	R_RX = 1,
	R_TX = 2,
	R_BURST = 3,
	R_CARRIER = 4,
	R_RSSI = 5,
	R_STOP = 6,
	R_RESET = 7,
	R_FORGET = 8,
	R_CONNECT = 9,
	R_DISCONNECT = 10,
	R_PAIR = 11,
	R_SLEEP = 12,
	R_RESUME = 13,
	R_DTM_START = 16,
	R_UNKNOWN = 17
};

static void radio(int argc, char **argv)
{
	static const struct {
		const char *name;
		uint8_t n;
	} names[15] = {
		{ "dtm", R_DTM },
		{ "rx", R_RX },
		{ "tx", R_TX },
		{ "burst", R_BURST },
		{ "cw", R_CARRIER },
		{ "rssi", R_RSSI },
		{ "stop", R_STOP },
		{ "reset", R_RESET },
		{ "forget-hosts", R_FORGET },
		{ "connect", R_CONNECT },
		{ "disconnect", R_DISCONNECT },
		{ "pair", R_PAIR },
		{ "suspend", R_SLEEP },
		{ "resume", R_RESUME },
		{ "dtmstart", R_DTM_START },
	};

	static const char R[] = "Radio: ";
	uint8_t which = R_UNKNOWN, b[12] = { 0 };
	uint16_t w;
	char *a[16] = { 0 };

	if (argc < 2) {
		debug_log("bad args\n\n");
		debug_log("%s", radio_help);
		return;
	}

	for (int i = 0; i < argc && i < 16; i++)
		a[i] = argv[i];
	for (unsigned i = 0; i < 15; i++)
		if (!strncmp(argv[1], names[i].name, strlen(names[i].name)))
			which = names[i].n;
	switch (which) {
	case R_DTM:
		debug_log("%sDTM\n", R);
		if (argc != 6) {
			debug_log(
				"bad args: radio dtm cmd_hex freq len payload_hex\n");
			return;
		}

		b[0] = (uint8_t)number(a[2], 16);
		b[1] = (uint8_t)number(a[3], 10);
		b[2] = (uint8_t)number(a[4], 10);
		b[3] = (uint8_t)number(a[5], 16);
		radio_test(NRF_DTM_COMMAND, b, 4, radio_result);
		break;
	case R_RX:
		b[0] = (uint8_t)number(a[2], 10);
		debug_log("%sRX: chan %d\n", R, b[0]);
		radio_test(NRF_TEST_RECEIVE, b, 1, radio_result);
		break;
	case R_TX:
		b[4] = (uint8_t)number(a[2], 10);
		w = (uint16_t)number(a[3], 10);
		memcpy(b + 2, &w, 2);
		w = (uint16_t)number(a[4], 10);
		memcpy(b, &w, 2);
		debug_log("%sTX: chan %d @ %d, %d cnt\n", R, b[4],
		          (uint16_t)number(a[3], 10), w);
		radio_test(NRF_TEST_SEND, b, 5, radio_result);
		break;
	case R_BURST: {
		unsigned chans = (unsigned)(argc - 4);
		if (chans >= 8) {
			debug_log(
				"%sbad args: radio burst {rx/tx} power {0-%i chans}\n",
				R, 7);
			return;
		}

		b[0] = alike("tx", argv[2]);
		b[1] = (uint8_t)number(a[3], 10);
		memset(b + 2, 0xFF, 7);
		debug_log("%sBurst: %s %i pwr, chans: ", R, b[0] ? "TX" : "RX",
		          b[1]);

		for (unsigned i = 0; i < chans; i++) {
			b[2 + i] = (uint8_t)number(a[4 + i], 10);
			debug_printf("%i ", b[2 + i]);
		}

		radio_test(NRF_TEST_BURST, b, 9, radio_result);
		break;
	}
	case R_CARRIER:
		b[0] = (uint8_t)number(a[2], 10);
		debug_log("%sCW-chan %d\n", R, b[0]);
		radio_test(NRF_TEST_CARRIER, b, 1, radio_result);
		break;
	case R_RSSI:
		b[2] = (uint8_t)number(a[2], 10);
		w = (uint16_t)number(a[3], 10);
		memcpy(b, &w, 2);
		debug_log("%sRSSI-chan %d\n", R, b[2]);
		radio_test(NRF_TEST_SIGNAL, b, 3, radio_result);
		break;
	case R_STOP:
		debug_log("%stest stop\n", R);
		radio_test_stop();
		break;
	case R_RESET:
		debug_log("%sreset\n", R);
		radio_test_reset();
		break;
	case R_FORGET:
		debug_log("%sforget hosts\n", R);
		radio_forget();
		break;
	case R_CONNECT:
		debug_log("%sconnect\n", R);
		radio_start_connecting();
		break;
	case R_DISCONNECT:
		debug_log("%sdisconnect\n", R);
		radio_disconnect();
		break;
	case R_PAIR:
		if (config_int("radio", 0)) {
			debug_log("%sstart pairing\n", R);
			radio_pair();
		} else
			debug_log("%sdisabled\n", R);
		break;
	case R_SLEEP:
		debug_log("%ssuspend\n", R);
		radio_sleep();
		break;
	case R_RESUME:
		debug_log("%sresume\n", R);
		radio_resume();
		break;
	case R_DTM_START:
		debug_log("%sSending DTM start...\n", R);
		if (!radio_test_start(radio_result))
			debug_log("%sFailed to send DTM start\n", R);
		break;
	default:
		debug_log("%s", radio_help);
	}
}

static void tasks(int argc, char **argv)
{
	static uint32_t before[24], total_before;
	static TaskStatus_t t[15];
	uint32_t total, now = time_ms();

	(void)argc;
	(void)argv;

	debug_printf("\n--- %d:%d - %u tasks ---\n", (int)(now / 60000),
	             (int)(now / 1000 % 60),
	             (unsigned)uxTaskGetNumberOfTasks());
	UBaseType_t n = uxTaskGetSystemState(t, 15, &total);
	float all = (float)(total - total_before);
	total_before = total;

	for (UBaseType_t i = 0; i < n; i++) {
		uint32_t id = t[i].xTaskNumber % 24,
			 spent = t[i].ulRunTimeCounter - before[id];
		uint32_t percent =
			(uint32_t)((float)spent / all * 100.0f + 0.5f);
		before[id] = t[i].ulRunTimeCounter;
		debug_printf(
			"%c id: %2d pri: %2u stack free: %4u time: %3u%% %s\n",
			t[i].eCurrentState <= 4 ? " RBSD"[t[i].eCurrentState] :
						  ' ',
			(int)id, (unsigned)t[i].uxCurrentPriority,
			(unsigned)t[i].usStackHighWaterMark * 4,
			(unsigned)percent, t[i].pcTaskName);
	}

	debug_printf("%d%% busy\n", load_busy());
}

static void flash_info(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	regions_show();
}

static void route(int argc, char **argv)
{
	uint8_t r = msg_route();

	if (argc < 2)
		debug_log("MSG route: %s\n", r == ROUTE_USB   ? "USB" :
		                             r == ROUTE_RADIO ? "wireless" :
		                                                "none");
	else if (alike(argv[1], "USB")) {
		debug_log("MSG route USB\n");
		msg_set_route(ROUTE_USB);
	} else if (alike(argv[1], "wireless")) {
		debug_log("MSG route wireless\n");
		msg_set_route(ROUTE_RADIO);
	} else
		debug_log("Unknown setting for route\n");
}

static void mp2667(int argc, char **argv)
{
	if (!battery.charger) {
		debug_log("BM disabled\n");
		return;
	}

	if (argc >= 3) {
		bool on = same(argv[2], "on");

		if (same(argv[1], "dump")) {
			battery_dump = !battery_dump;
			if (on)
				battery_dump = true;
			else if (same(argv[2], "off"))
				battery_dump = false;
		}

		if (on || same(argv[2], "off")) {
			if (same(argv[1], "charge"))
				mp2667_charge(on);
			if (same(argv[1], "hiz"))
				mp2667_hiz(on);
		}
	}

	battery_print();
}

static void user_data(int argc, char **argv)
{
	userdata_command(argc, argv);
}

static void power(int argc, char **argv)
{
	if (argc >= 2 && same(argv[1], "get")) {
		debug_log("PM: level %d\n", power_state());
		return;
	}

	if (argc >= 3 && same(argv[1], "set")) {
		int v = 0;
		for (const char *p = argv[2]; *p >= '0' && *p <= '9' && v < 100;
		     p++)
			v = v * 10 + *p - '0';
		if (v < POWER_INIT) {
			debug_log("PM: level %d\n", v);
			power_request(v);
		} else
			debug_log("PM: bad level %d\n", v);
		return;
	}

	debug_log("power <cmd> [params]:\n\tget\n\tset <level>\n");
}

static const struct {
	const char *name;
	void (*f)(int, char **);
	const char *help;
} commands[] = {
	{ "help", help, "help <cmd>: list command's help\n" },
	{ "info", info, "Display ser. #, HWID, etc.\n" },
	{ "set_gpio_level", set_gpio_level, gpio_level },
	{ "get_gpio_level", get_gpio_level, gpio_get },
	{ "set_gpio_dir", set_gpio_dir, gpio_dir },
	{ "spi", spi, "SPI shell disabled\n" },
	{ "watchman", watchman, "watchman [resume | suspend]\n" },
	{ "imu", imu, imu_help },
	{ "usb", usb, "USB [start | stop]\n" },
	{ "wdt", wdt, "Enables/disables WDT petting\n" },
	{ "reset", reset, "Resets system\n" },
	{ "shutdown", shutdown, "Shuts system off\n" },
	{ "tasks", tasks, "tasks - print task cpu and stack usage.\n" },
	{ "sob", sob, "SOB shell disabled\n" },
	{ "flash_info", flash_info, "Print partition table\n" },
	{ "user_flash", user_flash,
	  "user_flash erase - Erases entire flash, HWID & Vendor data\n" },
	{ "queue", nothing, "queue - prints peak queue usage\n" },
	{ "route", route, "Get / set message routing.\n" },
	{ "battery", battery_cmd, "Show battery / power status" },
	{ "mp2667", mp2667, "Show battery / power status" },
	{ "config", config, "config\n" },
	{ "user_data", user_data,
	  "user_data header       header information\nuser_data entry <name> information on the named entry\n"
	  "user_data all          information the header and all entries\n" },
#ifdef BOARD_CAPSENSE
	{ "fingers", fingers, fingers_help },
#endif
#ifdef BOARD_TRACKPAD
	{ "trackpad", trackpad, trackpad_help },
#endif
	{ "lep", lep,
	  "lep           (print status)\nlep suspend\nlep resume\n" },
	{ "schedule", schedule,
	  "schedule\nschedule disable\nschedule enable\nschedule apply <seconds> <32b sensor mask, base16>\nschedule beams [off | on | test]\n" },
	{ "fpga", fpga, "fpga suspend\nfpga resume\n" },
	{ "power", power, "power <cmd> [params]:\n\tget\n\tset <level>\n" },
	{ "haptics", haptics,
	  "Haptics function: \n\tPlay haptics song w/ arg #1\n\tSend Pulses with 3 args: <duration_us> <count> <interval_us> " },
	{ "radio", radio, radio_help },
};

#define COMMANDS (sizeof commands / sizeof *commands)

static void help(int argc, char **argv)
{
	if (argc == 1) {
		debug_printf(
			"Commands are called in the form: \"cmd <param1> <param2> ... \"\n");
		debug_printf("Do not use parentheses or commas.\n\n");
		debug_printf("e.g. set_gpio_level A 1 high\n\n");

		for (unsigned i = 0; i < COMMANDS; i++)
			debug_printf("%s\n", commands[i].name);

		debug_putc('\n');
		return;
	}

	for (unsigned i = 0; i < COMMANDS; i++)
		if (same(argv[1], commands[i].name)) {
			debug_printf("%s", commands[i].help);
			debug_putc('\n');
			return;
		}
	debug_printf(" Unknown Command %s\n", argv[1]);
}

void shell_command(int argc, char **argv)
{
	for (unsigned i = 0; i < COMMANDS; i++)
		if (same(argv[0], commands[i].name)) {
			commands[i].f(argc, argv);
			debug_putc('\n');
			return;
		}
	debug_printf(" Unknown Command %s\n", argv[0]);
}
