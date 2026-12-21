/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef CONF_USB_H
#define CONF_USB_H
#include <compiler.h>
#define USB_DEVICE_VENDOR_ID      0x28DE        /* as the original */
#define USB_DEVICE_PRODUCT_ID     0x2300
#define USB_DEVICE_MAJOR_VERSION  2
#define USB_DEVICE_MINOR_VERSION  0
#define USB_DEVICE_POWER          500
#define USB_DEVICE_ATTR           USB_CONFIG_ATTR_BUS_POWERED
#define USB_DEVICE_MANUFACTURE_NAME "Borealis"
#define UDC_GET_EXTRA_STRING() usb_extra_string()      /* the product's name comes from the setting "product_name" */
extern bool usb_extra_string(void);
#define USB_DEVICE_GET_SERIAL_NAME_POINTER identity_serial
#define USB_DEVICE_GET_SERIAL_NAME_LENGTH  12
extern uint8_t identity_serial[];
#define USB_DEVICE_EP_CTRL_SIZE   64
#define USB_DEVICE_NB_INTERFACE   4
#define USB_DEVICE_MAX_EP         5
#define UDD_USB_INT_LEVEL         9
#define UDC_VBUS_EVENT(b)
#define UDC_SOF_EVENT()     usb_sof()
extern void usb_sof(void);
#define UDC_SUSPEND_EVENT() usb_suspended()
#define UDC_RESUME_EVENT()  usb_resumed()
extern void usb_suspended(void);
extern void usb_resumed(void);
#endif
