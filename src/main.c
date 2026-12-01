/*
 * ch32-usb-morse entry point for nanoCH32V305 (CH32V305RBT6).
 */

#include <stdbool.h>
#include <stdint.h>

#include "board.h"
#include "ch32v30x.h"
#include "dbg.h"
#include "led.h"
#include "morse_usb_proto.h"
#include "sdio_hal.h"
#include "tusb.h"
#include "usb_morse.h"

#ifndef ENABLE_SDIO_HS
#define ENABLE_SDIO_HS 0
#endif

#ifndef SDIO_DS_CLOCK_HZ
#define SDIO_DS_CLOCK_HZ 24000000U
#endif

#ifndef SDIO_FORCE_1BIT
#define SDIO_FORCE_1BIT 0
#endif

static morse_usb_proto_t g_morse_usb;

static void on_sdio_irq(void *ctx)
{
	morse_usb_proto_notify_sdio_irq((morse_usb_proto_t *)ctx);
}

int main(void)
{
	board_init();
	led_init();
	sdio_hal_init(on_sdio_irq, &g_morse_usb);

	dbg_printf("\n=== ch32-usb-morse (CH32V305RBT6) ===\n");
	dbg_printf("SDIO DCTRL2 RANDOM_LEN_EN: %s\n",
		   sdio_hal_probe_dctrl2() ? "supported" : "absent (OP=1 split fallback)");
#if ENABLE_SDIO_HS
	dbg_printf("SDIO clock target: 48 MHz (High-Speed, %s)\n",
		   SDIO_FORCE_1BIT ? "1-bit" : "4-bit");
#else
	dbg_printf("SDIO clock target: %u MHz (Default-Speed, %s)\n",
		   (unsigned int)(SDIO_DS_CLOCK_HZ / 1000000U),
		   SDIO_FORCE_1BIT ? "1-bit" : "4-bit");
#endif

	usb_morse_bind(&g_morse_usb);
	morse_usb_proto_init(&g_morse_usb,
			     sdio_hal_ops(), NULL,
			     usb_morse_ops(), NULL,
			     ENABLE_SDIO_HS != 0);

	tusb_rhport_init_t dev_init = {
		.role  = TUSB_ROLE_DEVICE,
		.speed = TUSB_SPEED_AUTO,
	};
	tusb_init(BOARD_TUD_RHPORT, &dev_init);

	__enable_irq();

	while (1) {
		tud_task();
		morse_usb_proto_poll(&g_morse_usb);
		led_poll(&g_morse_usb, board_millis());
	}
}
