/*
 * Byte-level validation of src/usb_descriptors.c against Morse Micro USB requirements.
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "board.h"
#include "tusb.h"

static tusb_speed_t g_test_speed = TUSB_SPEED_HIGH;

void board_read_uid(uint32_t uid[3])
{
	uid[0] = 0x12345678U;
	uid[1] = 0x9ABCDEF0U;
	uid[2] = 0xCAFEBABEU;
}

tusb_speed_t tud_speed_get(void)
{
	return g_test_speed;
}

static uint16_t get_le16(const uint8_t *p)
{
	return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static void check_config_descriptor(const uint8_t *cfg, uint8_t expected_desc_type,
				    uint16_t expected_bulk_mps, uint8_t expected_int_interval)
{
	assert(cfg != NULL);
	assert(cfg[0] == 9U);
	assert(cfg[1] == expected_desc_type);

	uint16_t total_len = get_le16(&cfg[2]);
	assert(total_len == 39U);
	assert(cfg[4] == 1U);     /* bNumInterfaces */
	assert(cfg[5] == 1U);     /* bConfigurationValue */
	assert(cfg[7] == 0xA0U);  /* bmAttributes: Bus-powered + Remote Wakeup */

	const uint8_t *p = cfg + cfg[0];
	const uint8_t *end = cfg + total_len;

	/* Interface 0: vendor-specific, 3 endpoints */
	assert(p + 9U <= end);
	assert(p[0] == 9U);
	assert(p[1] == TUSB_DESC_INTERFACE);
	assert(p[4] == 3U); /* bNumEndpoints */
	assert(p[5] == TUSB_CLASS_VENDOR_SPECIFIC);
	assert(p[6] == 0xFFU);
	assert(p[7] == 0xFFU);
	p += p[0];

	/* ep[0]: Interrupt IN 0x81, MPS=8 */
	assert(p + 7U <= end);
	assert(p[0] == 7U);
	assert(p[1] == TUSB_DESC_ENDPOINT);
	assert(p[2] == 0x81U);
	assert((p[3] & 0x03U) == TUSB_XFER_INTERRUPT);
	assert(get_le16(&p[4]) == 8U);
	assert(p[6] == expected_int_interval);
	p += p[0];

	/* ep[1]: Bulk OUT 0x02 */
	assert(p + 7U <= end);
	assert(p[0] == 7U);
	assert(p[1] == TUSB_DESC_ENDPOINT);
	assert(p[2] == 0x02U);
	assert((p[3] & 0x03U) == TUSB_XFER_BULK);
	assert(get_le16(&p[4]) == expected_bulk_mps);
	p += p[0];

	/* ep[2]: Bulk IN 0x82 */
	assert(p + 7U <= end);
	assert(p[0] == 7U);
	assert(p[1] == TUSB_DESC_ENDPOINT);
	assert(p[2] == 0x82U);
	assert((p[3] & 0x03U) == TUSB_XFER_BULK);
	assert(get_le16(&p[4]) == expected_bulk_mps);
	p += p[0];

	assert(p == end);
}

static void check_string_ascii(uint8_t idx, const char *expected)
{
	uint16_t const *s = tud_descriptor_string_cb(idx, 0x0409U);
	assert(s != NULL);

	size_t expected_len = strlen(expected);
	uint8_t bLength = (uint8_t)(s[0] & 0xFFU);
	uint8_t bDescriptorType = (uint8_t)(s[0] >> 8);
	assert(bDescriptorType == TUSB_DESC_STRING);
	assert(bLength == (uint8_t)(2U + expected_len * 2U));

	for (size_t i = 0U; i < expected_len; i++) {
		assert(s[1U + i] == (uint16_t)(uint8_t)expected[i]);
	}
}

int main(void)
{
	/* Device descriptor */
	const uint8_t *dev = tud_descriptor_device_cb();
	assert(dev != NULL);
	assert(dev[0] == 18U);
	assert(dev[1] == TUSB_DESC_DEVICE);
	assert(get_le16(&dev[2]) == 0x0200U);  /* bcdUSB */
	assert(dev[4] == TUSB_CLASS_VENDOR_SPECIFIC);
	assert(dev[7] == 64U);                 /* bMaxPacketSize0 */
	assert(get_le16(&dev[8]) == 0x325BU);  /* idVendor */
	assert(get_le16(&dev[10]) == 0x6100U); /* idProduct */
	assert(get_le16(&dev[12]) == 0x0200U); /* bcdDevice */
	assert(dev[14] == 1U);                 /* iManufacturer */
	assert(dev[15] == 2U);                 /* iProduct */
	assert(dev[16] == 3U);                 /* iSerialNumber */
	assert(dev[17] == 1U);                 /* bNumConfigurations */

	/* Device qualifier descriptor */
	const uint8_t *qual = tud_descriptor_device_qualifier_cb();
	assert(qual != NULL);
	assert(qual[0] == 10U);
	assert(qual[1] == TUSB_DESC_DEVICE_QUALIFIER);
	assert(get_le16(&qual[2]) == 0x0200U);
	assert(qual[7] == 64U);
	assert(qual[8] == 1U);

	/* High-Speed configuration + FS Other-Speed configuration */
	g_test_speed = TUSB_SPEED_HIGH;
	check_config_descriptor(tud_descriptor_configuration_cb(0U),
				TUSB_DESC_CONFIGURATION, 512U, 4U);
	check_config_descriptor(tud_descriptor_other_speed_configuration_cb(0U),
				TUSB_DESC_OTHER_SPEED_CONFIG, 64U, 1U);

	/* Full-Speed configuration + HS Other-Speed configuration */
	g_test_speed = TUSB_SPEED_FULL;
	check_config_descriptor(tud_descriptor_configuration_cb(0U),
				TUSB_DESC_CONFIGURATION, 64U, 1U);
	check_config_descriptor(tud_descriptor_other_speed_configuration_cb(0U),
				TUSB_DESC_OTHER_SPEED_CONFIG, 512U, 4U);

	/* String descriptors */
	uint16_t const *lang = tud_descriptor_string_cb(0U, 0U);
	assert(lang != NULL);
	assert(lang[0] == (uint16_t)((TUSB_DESC_STRING << 8) | 4U));
	assert(lang[1] == 0x0409U);

	check_string_ascii(1U, "ch32-usb-morse");
	check_string_ascii(2U, "CH32V305 Morse MM6108 USB Bridge");
	check_string_ascii(3U, "123456789ABCDEF0CAFEBABE");
	assert(tud_descriptor_string_cb(4U, 0x0409U) == NULL);

	printf("All usb_descriptors tests passed.\n");
	return 0;
}
