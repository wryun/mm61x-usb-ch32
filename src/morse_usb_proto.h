/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Hardware-independent Morse Micro USB protocol state machine (0x325b:0x6100).
 * Protocol framing and constants derived from MorseMicro/morse_driver (usb.c,
 * Copyright 2022-2024 Morse Micro, GPL-2.0-or-later).
 */

#ifndef MORSE_USB_PROTO_H_
#define MORSE_USB_PROTO_H_

#include <stdbool.h>
#include <stdint.h>

#include "sdio_hal.h"
#include "sdio_morse.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MORSE_USB_WRITE         0x00U
#define MORSE_USB_READ          0x80U
#define MORSE_USB_RESET         0x02U

#define MORSE_USB_CMD_SIZE      12U
#define MORSE_USB_INT_SIZE      8U
#define MORSE_USB_MAX_XFER_SIZE 16384U

#define REMOTE_WAKEUP_DEBOUNCE_MS 50U

#ifndef MORSE_USB_LED_MIN_XFER_LEN
#define MORSE_USB_LED_MIN_XFER_LEN 4U
#endif

typedef struct {
	bool (*arm_bulk_out)(void *ctx, uint8_t *buf, uint16_t len);
	bool (*send_bulk_in)(void *ctx, const uint8_t *buf, uint16_t len);
	bool (*send_int_in)(void *ctx, const uint8_t *buf, uint16_t len);
	void (*remote_wakeup)(void *ctx);
} morse_usb_ops_t;

typedef enum {
	MORSE_PROTO_UNCONFIGURED = 0,
	MORSE_PROTO_INIT_CARD,
	MORSE_PROTO_WAIT_CMD,
	MORSE_PROTO_EXEC_READ,
	MORSE_PROTO_WAIT_READ_IN,
	MORSE_PROTO_RECV_WRITE_DATA,
	MORSE_PROTO_EXEC_WRITE,
	MORSE_PROTO_EXEC_RESET,
} morse_proto_state_t;

typedef struct {
	sdio_morse_t sdio;
	const sdio_hal_ops_t *hal;
	void *hal_ctx;
	const morse_usb_ops_t *usb;
	void *usb_ctx;

	morse_proto_state_t state;
	bool configured;
	bool usb_suspended;
	bool remote_wakeup_en;
	uint16_t bulk_mps;

	bool ep_out_busy;
	bool ep_in_busy;
	bool int_in_busy;

	volatile bool sdio_irq_pending;
	bool irq_awaiting_host_ack;
	bool pending_async_wake_irq;
	bool has_remote_wake_ts;
	bool first_read_logged;
	uint32_t last_remote_wake_ms;

	uint32_t cmd_addr;
	uint32_t cmd_len;

	/* Monotonic telemetry counters for LED feedback */
	uint32_t stat_usb_bytes;
	uint32_t stat_tx_bytes;
	uint32_t stat_rx_bytes;
	uint32_t stat_sdio_errors;

	uint8_t cmd_buf[512] __attribute__((aligned(4)));
	uint8_t int_buf[MORSE_USB_INT_SIZE] __attribute__((aligned(4)));
	uint8_t xfer_buf[MORSE_USB_MAX_XFER_SIZE] __attribute__((aligned(4)));
} morse_usb_proto_t;

void morse_usb_proto_init(morse_usb_proto_t *ctx,
			  const sdio_hal_ops_t *hal, void *hal_ctx,
			  const morse_usb_ops_t *usb, void *usb_ctx,
			  bool enable_hs);

void morse_usb_proto_on_usb_reset(morse_usb_proto_t *ctx);
void morse_usb_proto_on_configured(morse_usb_proto_t *ctx, uint16_t bulk_mps);
void morse_usb_proto_on_usb_suspend(morse_usb_proto_t *ctx, bool suspended, bool remote_wakeup_en);

void morse_usb_proto_on_bulk_out(morse_usb_proto_t *ctx, bool ok, uint32_t xferred);
void morse_usb_proto_on_bulk_in(morse_usb_proto_t *ctx, bool ok, uint32_t xferred);
void morse_usb_proto_on_int_in(morse_usb_proto_t *ctx, bool ok, uint32_t xferred);

void morse_usb_proto_notify_sdio_irq(morse_usb_proto_t *ctx);
void morse_usb_proto_poll(morse_usb_proto_t *ctx);

#ifdef __cplusplus
}
#endif

#endif /* MORSE_USB_PROTO_H_ */
