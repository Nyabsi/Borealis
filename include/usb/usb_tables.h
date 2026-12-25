/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef USB_TABLES_H
#define USB_TABLES_H

#include "board_def.h"
#include "usb_protocol.h"
#include "usb_protocol_hid.h"

#define BYTES16(v) (v) & 0xFF, (v) >> 8

#define HID_USAGE_PAGE(v) 0x06, BYTES16(v)
#define HID_USAGE(v) 0x09, (v)
#define HID_COLLECTION(v) 0xA1, (v)
#define HID_END_COLLECTION 0xC0
#define HID_LOGICAL_MIN(v) 0x15, (v)
#define HID_LOGICAL_MAX(v) 0x26, BYTES16(v)
#define HID_REPORT_SIZE(v) 0x75, (v)
#define HID_REPORT_COUNT(v) 0x95, (v)
#define HID_REPORT_ID(v) 0x85, (v)
#define HID_INPUT(v) 0x81, (v)
#define HID_OUTPUT(v) 0x91, (v)
#define HID_FEATURE(v) 0xB1, (v)

#define HID_VENDOR_PAGE 0xFF00
#define HID_APPLICATION 0x01
#define HID_DATA_VAR_ABS 0x02

#define REPORT_BYTES \
	HID_LOGICAL_MIN(0), HID_LOGICAL_MAX(255), HID_REPORT_SIZE(8)

#define REPORTS_BEGIN                                     \
	HID_USAGE_PAGE(HID_VENDOR_PAGE), HID_USAGE(0x01), \
		HID_COLLECTION(HID_APPLICATION), REPORT_BYTES
#define REPORTS_END HID_END_COLLECTION

#define REPORT(id, n, item)                                   \
	HID_COLLECTION(HID_APPLICATION), HID_REPORT_COUNT(n), \
		HID_REPORT_ID(id), HID_USAGE(0x01), item, HID_END_COLLECTION
#define REPORT_IN(id, n) REPORT(id, n, HID_INPUT(HID_DATA_VAR_ABS))
#define REPORT_OUT(id, n) REPORT(id, n, HID_OUTPUT(HID_DATA_VAR_ABS))
#define REPORT_FEATURE(id, n) REPORT(id, n, HID_FEATURE(HID_DATA_VAR_ABS))

#define CONFIG_SIZE(interfaces, endpoints)                                   \
	(sizeof(usb_conf_desc_t) +                                           \
	 (interfaces) *                                                      \
	         (sizeof(usb_iface_desc_t) + sizeof(usb_hid_descriptor_t)) + \
	 (endpoints) * sizeof(usb_ep_desc_t))

#define CONFIG(interfaces, endpoints, string, ma)                             \
	sizeof(usb_conf_desc_t), USB_DT_CONFIGURATION,                        \
		BYTES16(CONFIG_SIZE(interfaces, endpoints)), (interfaces), 1, \
		(string), USB_CONFIG_ATTR_MUST_SET, USB_CONFIG_MAX_POWER(ma)

#define INTERFACE(number, endpoints, string, reports)                         \
	sizeof(usb_iface_desc_t), USB_DT_INTERFACE, (number), 0, (endpoints), \
		HID_CLASS, HID_SUB_CLASS_NOBOOT, HID_PROTOCOL_GENERIC,        \
		(string), sizeof(usb_hid_descriptor_t), USB_DT_HID,           \
		BYTES16(USB_HID_BDC_V1_11), USB_HID_NO_COUNTRY_CODE,          \
		USB_HID_NUM_DESC, USB_DT_HID_REPORT, BYTES16(sizeof(reports))

#define ENDPOINT(address, ms)                              \
	sizeof(usb_ep_desc_t), USB_DT_ENDPOINT, (address), \
		USB_EP_TYPE_INTERRUPT, BYTES16(64), (ms)
#define ENDPOINT_IN(n, ms) ENDPOINT(USB_EP_DIR_IN | (n), ms)
#define ENDPOINT_OUT(n, ms) ENDPOINT(USB_EP_DIR_OUT | (n), ms)

/* interface 1, optical */
UDC_DESC_STORAGE const uint8_t report_optical[] = {
	REPORTS_BEGIN,

	REPORT_IN(0x21, 57), /* pulses, 7 at a time */
	REPORT_IN(0x25, 63), /* pulses, 9 at a time */
	REPORT_IN(0x27, 58), /* hits */
	REPORT_IN(0x28, 63), /* pulses with their channels found */

	REPORTS_END,
};

/* interface 0, IMU and all the feature reports */
UDC_DESC_STORAGE const uint8_t report_imu[] = {
	REPORTS_BEGIN,

	REPORT_IN(0x20, 51), /* motion, the last three samples */

	REPORT_FEATURE(0x01, 2),  /* motion sensor ranges */
	REPORT_FEATURE(0x03, 46), /* lighthouse counters and status flags */
	REPORT_FEATURE(0x04, 4),  /* sync detection */
	REPORT_FEATURE(0x07, 4),  /* which pulse report to send */
	REPORT_FEATURE(0x05, 52), /* versions and hardware ID, SET keepalive */
	REPORT_FEATURE(0x08, 8),  /* SPI flash size, SET where to start */
	REPORT_FEATURE(0x09, 63), /* SPI flash, read or write the next piece */
	REPORT_FEATURE(0x06, 1),  /* pair the radio */
#ifndef BOARD_USB_REPORTS_INDEX
	REPORT_FEATURE(0x0B, 3), /* read an FPGA register */
	REPORT_FEATURE(0x0A, 3), /* write an FPGA register */
#endif
	REPORT_FEATURE(0x0C, 1),  /* FPGA sync input */
	REPORT_FEATURE(0x0D, 1),  /* sensor scheduling */
	REPORT_FEATURE(0x13, 63), /* as 0x05, longer */
	REPORT_FEATURE(0x15, 62),

	REPORT_OUT(0x01, 63), /* 1 restart, 5 bootloader */
	REPORT_BYTES,

	REPORT_FEATURE(0x10, 2),  /* stored settings start */
	REPORT_FEATURE(0x11, 63), /* stored settings next piece */
	REPORT_FEATURE(0x12, 1),  /* debug interface on or off */
#ifdef BOARD_USB_REPORTS_INDEX
	REPORT_FEATURE(0x16, 1),
#else
	REPORT_FEATURE(0x25, 2),
	REPORT_FEATURE(0x30, 4),
	REPORT_FEATURE(0x31, 16),
	REPORT_FEATURE(0x32, 63),
	REPORT_FEATURE(0x17, 1),
	REPORT_FEATURE(0x18, 17),
	REPORT_FEATURE(0x19, 63),
	REPORT_FEATURE(0x16, 3), /* restart, bootloader, restart parts */
#endif
	REPORT_FEATURE(0x20, 64), /* fixed answer */
	REPORT_FEATURE(0x21, 63), /* read kept text, SET types a command */
	REPORT_FEATURE(0x22, 63), /* how much kept text, SET rewinds */
	REPORT_FEATURE(0x24, 61), /* event log next records, SET rewinds */
#ifdef BOARD_MAPPED
	REPORT_FEATURE(0x23, 63), /* a controller's second processor */
#endif

	REPORTS_END,
};

/* interface 2, controller */
UDC_DESC_STORAGE const uint8_t report_controller[] = {
	REPORTS_BEGIN,

	HID_REPORT_COUNT(64),
	HID_USAGE(0x01),
	HID_INPUT(HID_DATA_VAR_ABS),

	HID_REPORT_SIZE(8),
	HID_REPORT_COUNT(64),
	HID_USAGE(0x01),
	HID_OUTPUT(HID_DATA_VAR_ABS),

	HID_REPORT_COUNT(64),
	HID_USAGE(0x01),
	HID_FEATURE(HID_DATA_VAR_ABS),

	REPORTS_END,
};

/* configuration with three HID interfaces */
UDC_DESC_STORAGE const uint8_t config_desc[] = {
	CONFIG(3, 5, 8, 500),

	INTERFACE(0, 2, 4, report_imu),
	ENDPOINT_IN(1, 1),
	ENDPOINT_OUT(2, 1),

	INTERFACE(1, 1, 5, report_optical),
	ENDPOINT_IN(3, 1),

	INTERFACE(2, 2, 6, report_controller),
	ENDPOINT_IN(4, 6),
	ENDPOINT_OUT(5, 32),
};

/* interface 0, IMU and all the feature reports */
UDC_DESC_STORAGE const uint8_t report_imu_debug[] = {
	REPORTS_BEGIN,

	REPORT_IN(0x20, 51),

	REPORT_FEATURE(0x01, 2),
	REPORT_FEATURE(0x03, 46),
	REPORT_FEATURE(0x04, 4),
	REPORT_FEATURE(0x07, 4),
	REPORT_FEATURE(0x05, 52),
	REPORT_FEATURE(0x08, 8),
	REPORT_FEATURE(0x09, 63),
	REPORT_FEATURE(0x06, 1),
#ifndef BOARD_USB_REPORTS_INDEX
	REPORT_FEATURE(0x0B, 3),
	REPORT_FEATURE(0x0A, 3),
#endif
	REPORT_FEATURE(0x0C, 1),
	REPORT_FEATURE(0x0D, 1),
	REPORT_FEATURE(0x13, 63),
	REPORT_BYTES,

	REPORT_FEATURE(0x10, 2),
	REPORT_FEATURE(0x11, 63),
	REPORT_FEATURE(0x15, 62),
#ifdef BOARD_USB_REPORTS_INDEX
	REPORT_FEATURE(0x12, 1),
	REPORT_FEATURE(0x16, 1),
#else
	REPORT_FEATURE(0x25, 2),
	REPORT_FEATURE(0x12, 1),
	REPORT_FEATURE(0x30, 4),
	REPORT_FEATURE(0x16, 3),
	REPORT_FEATURE(0x31, 16),
	REPORT_FEATURE(0x32, 63),
	REPORT_FEATURE(0x17, 1),
	REPORT_FEATURE(0x18, 17),
	REPORT_FEATURE(0x19, 63),
#endif
	REPORT_FEATURE(0x20, 64),
	REPORT_FEATURE(0x21, 63),
	REPORT_FEATURE(0x22, 63),
	REPORT_FEATURE(0x24, 61),
#ifdef BOARD_MAPPED
	REPORT_FEATURE(0x23, 63),
#endif

	REPORTS_END,
};

/* interface 2, controller */
UDC_DESC_STORAGE const uint8_t report_controller_debug[] = {
	REPORTS_BEGIN,

	HID_REPORT_COUNT(64), HID_USAGE(0x01), HID_INPUT(HID_DATA_VAR_ABS),

	HID_REPORT_COUNT(64), HID_USAGE(0x01), HID_FEATURE(HID_DATA_VAR_ABS),

	REPORTS_END,
};

/* interface 3, debug */
UDC_DESC_STORAGE const uint8_t report_debug[] = {
	REPORTS_BEGIN,

	HID_REPORT_COUNT(63),
	HID_REPORT_ID(0x76),
	HID_USAGE(0x01),
	HID_INPUT(HID_DATA_VAR_ABS),

	HID_REPORT_SIZE(8),
	HID_REPORT_COUNT(63),
	HID_REPORT_ID(0x76),
	HID_USAGE(0x01),
	HID_OUTPUT(HID_DATA_VAR_ABS),

	HID_REPORT_COUNT(63),
	HID_REPORT_ID(0x75),
	HID_USAGE(0x01),
	HID_FEATURE(HID_DATA_VAR_ABS),

	REPORTS_END,
};

/* configuration with four HID interfaces */
UDC_DESC_STORAGE const uint8_t config_desc_debug[] = {
	CONFIG(4, 5, 9, 500),

	INTERFACE(0, 1, 4, report_imu_debug),
	ENDPOINT_IN(1, 1),

	INTERFACE(1, 1, 5, report_optical),
	ENDPOINT_IN(3, 1),

	INTERFACE(2, 1, 6, report_controller_debug),
	ENDPOINT_IN(4, 6),

	INTERFACE(3, 2, 7, report_debug),
	ENDPOINT_IN(2, 1),
	ENDPOINT_OUT(5, 1),
};

#endif
