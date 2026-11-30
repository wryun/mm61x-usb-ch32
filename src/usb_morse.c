/*
 * TinyUSB custom class driver and CH32V305 USBHS remote wakeup handler.
 */

#include "usb_morse.h"

#include "board.h"
#include "ch32v30x.h"
#include "device/usbd_pvt.h"
#include "tusb.h"

#define EP_INT_IN   0x81U
#define EP_BULK_OUT 0x02U
#define EP_BULK_IN  0x82U

static morse_usb_proto_t *g_proto;
static uint8_t g_rhport;

__attribute__((interrupt, used)) void USBHS_IRQHandler(void)
{
	tud_int_handler(0);
}

static bool usb_arm_bulk_out(void *ctx, uint8_t *buf, uint16_t len)
{
	(void)ctx;
	return usbd_edpt_xfer(g_rhport, EP_BULK_OUT, buf, len, false);
}

static bool usb_send_bulk_in(void *ctx, const uint8_t *buf, uint16_t len)
{
	(void)ctx;
	return usbd_edpt_xfer(g_rhport, EP_BULK_IN, (uint8_t *)(uintptr_t)buf, len, false);
}

static bool usb_send_int_in(void *ctx, const uint8_t *buf, uint16_t len)
{
	(void)ctx;
	return usbd_edpt_xfer(g_rhport, EP_INT_IN, (uint8_t *)(uintptr_t)buf, len, false);
}

static void usb_remote_wakeup(void *ctx)
{
	(void)ctx;
	/*
	 * TinyUSB's dcd_wch_usbhs_v1.c leaves dcd_remote_wakeup() empty.
	 * Drive an 8 ms K-state resume pulse directly via USBHSD->HOST_CTRL.
	 */
	(void)tud_remote_wakeup();
	USBHSD->HOST_CTRL |= USBHS_UH_REMOTE_WKUP;
	board_delay_ms(8U);
	USBHSD->HOST_CTRL &= (uint8_t)~USBHS_UH_REMOTE_WKUP;
	board_delay_ms(1U);
}

static const morse_usb_ops_t g_usb_ops = {
	.arm_bulk_out  = usb_arm_bulk_out,
	.send_bulk_in  = usb_send_bulk_in,
	.send_int_in   = usb_send_int_in,
	.remote_wakeup = usb_remote_wakeup,
};

void usb_morse_bind(morse_usb_proto_t *proto)
{
	g_proto = proto;
}

const morse_usb_ops_t *usb_morse_ops(void)
{
	return &g_usb_ops;
}

static void morse_drv_init(void)
{
}

static bool morse_drv_deinit(void)
{
	return true;
}

static void morse_drv_reset(uint8_t rhport)
{
	(void)rhport;
	if (g_proto != NULL) {
		morse_usb_proto_on_usb_reset(g_proto);
	}
}

static uint16_t morse_drv_open(uint8_t rhport, tusb_desc_interface_t const *desc_itf, uint16_t max_len)
{
	const uint16_t expected_len = (uint16_t)(sizeof(tusb_desc_interface_t) +
						 3U * sizeof(tusb_desc_endpoint_t));
	if (desc_itf->bInterfaceClass != TUSB_CLASS_VENDOR_SPECIFIC ||
	    desc_itf->bNumEndpoints != 3U ||
	    max_len < expected_len) {
		return 0U;
	}

	g_rhport = rhport;
	uint16_t bulk_mps = 0U;
	const uint8_t *p = tu_desc_next(desc_itf);

	for (uint8_t i = 0; i < 3U; i++) {
		const tusb_desc_endpoint_t *ep = (const tusb_desc_endpoint_t *)p;
		if (tu_desc_type(p) != TUSB_DESC_ENDPOINT ||
		    tu_desc_len(p) < sizeof(tusb_desc_endpoint_t)) {
			return 0U;
		}
		if (!usbd_edpt_open(rhport, ep)) {
			return 0U;
		}
		if (ep->bEndpointAddress == EP_BULK_OUT) {
			bulk_mps = tu_edpt_packet_size(ep);
		}
		p = tu_desc_next(p);
	}

	if (bulk_mps == 0U) {
		return 0U;
	}

	if (g_proto != NULL) {
		morse_usb_proto_on_configured(g_proto, bulk_mps);
	}
	return expected_len;
}

static bool morse_drv_control_xfer_cb(uint8_t rhport, uint8_t stage, tusb_control_request_t const *request)
{
	(void)rhport;
	(void)stage;
	(void)request;
	return false;
}

static bool morse_drv_xfer_cb(uint8_t rhport, uint8_t ep_addr, xfer_result_t result, uint32_t xferred_bytes)
{
	(void)rhport;
	if (g_proto == NULL) {
		return false;
	}

	bool ok = (result == XFER_RESULT_SUCCESS);
	if (ep_addr == EP_BULK_OUT) {
		morse_usb_proto_on_bulk_out(g_proto, ok, xferred_bytes);
	} else if (ep_addr == EP_BULK_IN) {
		morse_usb_proto_on_bulk_in(g_proto, ok, xferred_bytes);
	} else if (ep_addr == EP_INT_IN) {
		morse_usb_proto_on_int_in(g_proto, ok, xferred_bytes);
	}
	return true;
}

static const usbd_class_driver_t morse_class_driver = {
	.name            = "MORSE_USB",
	.init            = morse_drv_init,
	.deinit          = morse_drv_deinit,
	.reset           = morse_drv_reset,
	.open            = morse_drv_open,
	.control_xfer_cb = morse_drv_control_xfer_cb,
	.xfer_cb         = morse_drv_xfer_cb,
	.xfer_isr        = NULL,
	.sof             = NULL,
};

usbd_class_driver_t const *usbd_app_driver_get_cb(uint8_t *driver_count)
{
	*driver_count = 1U;
	return &morse_class_driver;
}

void tud_suspend_cb(bool remote_wakeup_en)
{
	if (g_proto != NULL) {
		morse_usb_proto_on_usb_suspend(g_proto, true, remote_wakeup_en);
	}
}

void tud_resume_cb(void)
{
	if (g_proto != NULL) {
		morse_usb_proto_on_usb_suspend(g_proto, false, false);
	}
}
