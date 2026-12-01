/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * USB 2.0 descriptors emulating the Morse Micro USB interface for MM6108.
 * VID 0x325b, PID 0x6100, EP1 IN (Interrupt 8B), EP2 OUT (Bulk), EP2 IN (Bulk).
 *
 * Interface/endpoint layout derived from MorseMicro/morse_driver (usb.c,
 * Copyright 2022-2024 Morse Micro, GPL-2.0-or-later), using TinyUSB (MIT)
 * descriptor definitions and callbacks.
 */

#include <stdint.h>
#include <string.h>

#include "board.h"
#include "tusb.h"

#define MORSE_USB_VID 0x325BU
#define MORSE_USB_PID 0x6100U
#define MORSE_USB_BCD 0x0200U

#define EP_INT_IN     0x81U
#define EP_BULK_OUT   0x02U
#define EP_BULK_IN    0x82U

#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + 9U + 7U * 3U)

static const tusb_desc_device_t desc_device = {
	.bLength            = sizeof(tusb_desc_device_t),
	.bDescriptorType    = TUSB_DESC_DEVICE,
	.bcdUSB             = 0x0200U,
	.bDeviceClass       = TUSB_CLASS_VENDOR_SPECIFIC,
	.bDeviceSubClass    = 0xFFU,
	.bDeviceProtocol    = 0xFFU,
	.bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,
	.idVendor           = MORSE_USB_VID,
	.idProduct          = MORSE_USB_PID,
	.bcdDevice          = MORSE_USB_BCD,
	.iManufacturer      = 0x01U,
	.iProduct           = 0x02U,
	.iSerialNumber      = 0x03U,
	.bNumConfigurations = 0x01U,
};

static const tusb_desc_device_qualifier_t desc_device_qualifier = {
	.bLength            = sizeof(tusb_desc_device_qualifier_t),
	.bDescriptorType    = TUSB_DESC_DEVICE_QUALIFIER,
	.bcdUSB             = 0x0200U,
	.bDeviceClass       = TUSB_CLASS_VENDOR_SPECIFIC,
	.bDeviceSubClass    = 0xFFU,
	.bDeviceProtocol    = 0xFFU,
	.bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,
	.bNumConfigurations = 0x01U,
	.bReserved          = 0x00U,
};

#define MORSE_CONFIG_DESC(_bulk_mps, _int_interval) \
	TUD_CONFIG_DESCRIPTOR(1, 1, 0, CONFIG_TOTAL_LEN, TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, 500), \
	9, TUSB_DESC_INTERFACE, 0, 0, 3, TUSB_CLASS_VENDOR_SPECIFIC, 0xFF, 0xFF, 0, \
	7, TUSB_DESC_ENDPOINT, EP_INT_IN,   TUSB_XFER_INTERRUPT, U16_TO_U8S_LE(8), (_int_interval), \
	7, TUSB_DESC_ENDPOINT, EP_BULK_OUT, TUSB_XFER_BULK,      U16_TO_U8S_LE(_bulk_mps), 0, \
	7, TUSB_DESC_ENDPOINT, EP_BULK_IN,  TUSB_XFER_BULK,      U16_TO_U8S_LE(_bulk_mps), 0

static const uint8_t desc_hs_configuration[] = {
	MORSE_CONFIG_DESC(512, 4) /* 2^(4-1)*125us = 1 ms */
};

static const uint8_t desc_fs_configuration[] = {
	MORSE_CONFIG_DESC(64, 1)  /* 1 ms */
};

static uint8_t desc_other_speed_buf[CONFIG_TOTAL_LEN];

static const char *const string_desc_arr[] = {
	(const char[]){ 0x09, 0x04 },
	"ch32-usb-morse",
	"CH32V305 Morse MM6108 USB Bridge",
};

static uint16_t desc_str_buf[36];

uint8_t const *tud_descriptor_device_cb(void)
{
	return (uint8_t const *)&desc_device;
}

uint8_t const *tud_descriptor_device_qualifier_cb(void)
{
	return (uint8_t const *)&desc_device_qualifier;
}

uint8_t const *tud_descriptor_configuration_cb(uint8_t index)
{
	(void)index;
	return (tud_speed_get() == TUSB_SPEED_HIGH) ? desc_hs_configuration : desc_fs_configuration;
}

uint8_t const *tud_descriptor_other_speed_configuration_cb(uint8_t index)
{
	(void)index;
	const uint8_t *src = (tud_speed_get() == TUSB_SPEED_HIGH)
				 ? desc_fs_configuration
				 : desc_hs_configuration;
	memcpy(desc_other_speed_buf, src, sizeof(desc_other_speed_buf));
	desc_other_speed_buf[1] = TUSB_DESC_OTHER_SPEED_CONFIG;
	return desc_other_speed_buf;
}

static void write_hex_u32(uint16_t *dst, uint32_t v)
{
	static const char hex[] = "0123456789ABCDEF";

	for (int i = 7; i >= 0; i--) {
		dst[7 - i] = (uint16_t)hex[(v >> (i * 4)) & 0xFU];
	}
}

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
	(void)langid;
	uint8_t chr_count = 0U;

	if (index == 0U) {
		memcpy(&desc_str_buf[1], string_desc_arr[0], 2U);
		chr_count = 1U;
	} else if (index == 3U) {
		uint32_t uid[3];
		board_read_uid(uid);
		write_hex_u32(&desc_str_buf[1], uid[0]);
		write_hex_u32(&desc_str_buf[9], uid[1]);
		write_hex_u32(&desc_str_buf[17], uid[2]);
		chr_count = 24U;
	} else if (index < (sizeof(string_desc_arr) / sizeof(string_desc_arr[0]))) {
		const char *str = string_desc_arr[index];
		size_t len = strlen(str);
		if (len > 35U) {
			len = 35U;
		}
		for (size_t i = 0; i < len; i++) {
			desc_str_buf[1U + i] = (uint16_t)(uint8_t)str[i];
		}
		chr_count = (uint8_t)len;
	} else {
		return NULL;
	}

	desc_str_buf[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2U * chr_count + 2U));
	return desc_str_buf;
}
