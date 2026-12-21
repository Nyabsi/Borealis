/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "identity.h"
#include "board_def.h"
#include "debug.h"
#include "flash_regions.h"
#include "crc.h"
#include "flash.h"
#include "fpga_driver.h"
#include "persist.h"
#include "watchman.h"
#include <efc.h>
#include <string.h>

uint8_t identity_serial[13] = "LHR-00000000";

static uint8_t
	version_report[64] = {
		0x05, 0,    0,    0,    0,    3,    0,    0,    0,   'W',
		'M',  'B',  'U',  'I',  'L',  'D',  '-',  'W',  '6', '4',
		'$',  0,    0,    0,    0,    'w',  'm',  'b',  'u', 'i',
		'l',  'd',  '-',  'w',  '6',  '4',  0,    0,    0,   0,
		0,    0x09, 0x00, 0x04, 0xF1, /* hardware ID, replaced at the start */
		0,    0,    0,    0,    0x33, 0x00, 0xFF, 0x0F,
	};

uint32_t identity_firmware_version(void)
{
	return version_report[1] | version_report[2] << 8 |
	       version_report[3] << 16 | (uint32_t)version_report[4] << 24;
}

static uint32_t serial_number;

uint32_t identity_serial_number(void)
{
	return serial_number;
}

/* the user signature holds mark, 1, hardware ID, and vendor data from byte 256 */
static uint32_t sig[128];

uint8_t identity_vendor_data(uint8_t *to, uint32_t n, uint32_t from)
{
	if (from > 0xFF)
		from = 0x100;
	if (n > 0x100 - from)
		n = 0x100 - from;

	memcpy(to, (const uint8_t *)sig + 0x100 + from, n);
	debug_log("HWID: Read %i bytes vendor data\n", (int)n);

	return (uint8_t)n;
}

void identity_signature_erase(void)
{
	memset(sig, 0xFF, sizeof sig);
	/* the hardware ID reads 0xFFFFFFFF until the restart */
	memset(version_report + 41, 0xFF, 4);
	__disable_irq();
	efc_perform_command(EFC, EFC_FCMD_EUS, 0);
	__enable_irq();
}

void identity_read(void)
{
	uint32_t id[4] = { 0 };

	__disable_irq();
	CMCC->CMCC_CTRL = 0;

	while (CMCC->CMCC_SR & 1u) {
	}

	efc_perform_read_sequence(EFC, EFC_FCMD_STUS, EFC_FCMD_SPUS, sig, 128);
	efc_perform_read_sequence(EFC, EFC_FCMD_STUI, EFC_FCMD_SPUI, id, 4);
	CMCC->CMCC_MAINT0 = 1;
	CMCC->CMCC_CTRL = 1;
	__enable_irq();

	/* no signature */
	if (sig[0] != 0xA5101C24) {
		sig[1] = 1;
		sig[2] = BOARD_HWID_UNSET;
		sig[3] = 0;
	}

	for (int i = 0; i < 4; i++)
		version_report[41 + i] = sig[2] >> (8 * i);
	for (int i = 0; i < 4; i++)
		version_report[45 + i] = sig[3] >> (8 * i);

	uint32_t version = BUILD_TIME;
	memcpy(version_report + 1, &version, 4);

	uint32_t s = serial_number = crc32((const uint8_t *)id, 16);
	for (int i = 0; i < 8; i++)
		identity_serial[4 + i] =
			"0123456789ABCDEF"[(s >> (28 - 4 * i)) & 15];

	debug_log("[usb] S/N: = [%s]\n", (const char *)identity_serial);
}

uint32_t identity_hwid(void)
{
	return version_report[41] | version_report[42] << 8 |
	       version_report[43] << 16 | (uint32_t)version_report[44] << 24;
}

uint8_t identity_version_report(uint8_t *d, uint8_t id)
{
	uint8_t len;

	fpga_ids(version_report + 49);

	for (int i = 0; i < 4; i++)
		version_report[53 + i] = persist_get(P_BOOTLOADER_VERSION) >>
		                         (8 * i);

	memcpy(d, version_report + 1, len = id == WM_VERSION ? 52 : 63);
	return len;
}
