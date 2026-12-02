/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Hardware-independent Morse Micro USB protocol state machine.
 * Derived from MorseMicro/morse_driver (usb.c, Copyright 2022-2024 Morse Micro,
 * GPL-2.0-or-later).
 */

#include "morse_usb_proto.h"

#include <string.h>

#include "dbg.h"

static uint32_t read_le32(const uint8_t *p)
{
	return (uint32_t)p[0] |
	       ((uint32_t)p[1] << 8) |
	       ((uint32_t)p[2] << 16) |
	       ((uint32_t)p[3] << 24);
}

static void arm_cmd_out(morse_usb_proto_t *ctx)
{
	if (!ctx->configured || ctx->ep_out_busy) {
		return;
	}
	ctx->state = MORSE_PROTO_WAIT_CMD;
	if (ctx->usb->arm_bulk_out(ctx->usb_ctx, ctx->cmd_buf, ctx->bulk_mps)) {
		ctx->ep_out_busy = true;
	}
}

static void maybe_recheck_sdio_irq(morse_usb_proto_t *ctx)
{
	if (ctx->irq_awaiting_host_ack && ctx->sdio.card_ready && !ctx->sdio.chip_asleep) {
		ctx->irq_awaiting_host_ack = false;
		if (ctx->hal->recheck_sdio_irq(ctx->hal_ctx)) {
			ctx->sdio_irq_pending = true;
		}
	}
}

static void trigger_remote_wakeup(morse_usb_proto_t *ctx)
{
	if (!ctx->remote_wakeup_en || ctx->usb->remote_wakeup == NULL) {
		return;
	}

	uint32_t now = ctx->hal->millis(ctx->hal_ctx);
	if (ctx->has_remote_wake_ts &&
	    (uint32_t)(now - ctx->last_remote_wake_ms) < REMOTE_WAKEUP_DEBOUNCE_MS) {
		return;
	}

	ctx->has_remote_wake_ts = true;
	ctx->last_remote_wake_ms = now;
	ctx->usb->remote_wakeup(ctx->usb_ctx);
}

void morse_usb_proto_init(morse_usb_proto_t *ctx,
			  const sdio_hal_ops_t *hal, void *hal_ctx,
			  const morse_usb_ops_t *usb, void *usb_ctx,
			  bool enable_hs)
{
	memset(ctx, 0, sizeof(*ctx));
	ctx->hal = hal;
	ctx->hal_ctx = hal_ctx;
	ctx->usb = usb;
	ctx->usb_ctx = usb_ctx;
	sdio_morse_init(&ctx->sdio, hal, hal_ctx, enable_hs);
	ctx->state = MORSE_PROTO_UNCONFIGURED;
}

void morse_usb_proto_on_usb_reset(morse_usb_proto_t *ctx)
{
	dbg_printf("usb: reset\n");
	ctx->configured = false;
	ctx->usb_suspended = false;
	ctx->remote_wakeup_en = false;
	ctx->bulk_mps = 0U;
	ctx->ep_out_busy = false;
	ctx->ep_in_busy = false;
	ctx->int_in_busy = false;
	if (ctx->sdio.card_ready) {
		ctx->hal->mask_sdio_irq(ctx->hal_ctx, false);
	}
	ctx->sdio_irq_pending = false;
	ctx->irq_awaiting_host_ack = false;
	ctx->pending_async_wake_irq = false;
	ctx->has_remote_wake_ts = false;
	ctx->first_read_logged = false;
	ctx->state = MORSE_PROTO_UNCONFIGURED;
}

void morse_usb_proto_on_configured(morse_usb_proto_t *ctx, uint16_t bulk_mps)
{
	dbg_printf("usb: configured mps=%u card_ready=%u\n",
		   (unsigned int)bulk_mps, (unsigned int)(ctx->sdio.card_ready ? 1U : 0U));
	ctx->configured = true;
	ctx->usb_suspended = false;
	ctx->bulk_mps = bulk_mps;
	ctx->ep_out_busy = false;
	ctx->ep_in_busy = false;
	ctx->int_in_busy = false;
	ctx->state = MORSE_PROTO_INIT_CARD;
}

void morse_usb_proto_on_usb_suspend(morse_usb_proto_t *ctx, bool suspended, bool remote_wakeup_en)
{
	if (suspended) {
		ctx->usb_suspended = true;
		ctx->remote_wakeup_en = remote_wakeup_en;

		if (ctx->state == MORSE_PROTO_WAIT_CMD && ctx->sdio.card_ready) {
			if (ctx->hal->get_busy(ctx->hal_ctx)) {
				ctx->pending_async_wake_irq = true;
				trigger_remote_wakeup(ctx);
			} else {
				sdio_morse_sleep(&ctx->sdio);
			}
		}
	} else {
		ctx->usb_suspended = false;
		ctx->has_remote_wake_ts = false;

		if (ctx->sdio.card_ready) {
			sdio_morse_wake(&ctx->sdio);
		}
		if (ctx->pending_async_wake_irq) {
			ctx->pending_async_wake_irq = false;
			ctx->sdio_irq_pending = true;
		}
		if (ctx->state == MORSE_PROTO_WAIT_CMD) {
			arm_cmd_out(ctx);
		}
	}
}

void morse_usb_proto_on_bulk_out(morse_usb_proto_t *ctx, bool ok, uint32_t xferred)
{
	ctx->ep_out_busy = false;
	if (!ctx->configured) {
		return;
	}

	if (!ok) {
		ctx->stat_sdio_errors++;
		arm_cmd_out(ctx);
		return;
	}

	ctx->stat_usb_bytes += xferred;

	if (ctx->state == MORSE_PROTO_WAIT_CMD) {
		if (xferred != MORSE_USB_CMD_SIZE) {
			ctx->stat_sdio_errors++;
			arm_cmd_out(ctx);
			return;
		}

		uint32_t dir  = read_le32(&ctx->cmd_buf[0]);
		uint32_t addr = read_le32(&ctx->cmd_buf[4]);
		uint32_t len  = read_le32(&ctx->cmd_buf[8]);

		ctx->cmd_addr = addr;
		ctx->cmd_len = len;

		if (dir == MORSE_USB_RESET) {
			ctx->state = MORSE_PROTO_EXEC_RESET;
			return;
		}

		if (len == 0U || len > MORSE_USB_MAX_XFER_SIZE) {
			ctx->stat_sdio_errors++;
			arm_cmd_out(ctx);
			return;
		}

		if (dir == MORSE_USB_READ) {
			ctx->state = MORSE_PROTO_EXEC_READ;
		} else if (dir == MORSE_USB_WRITE) {
			ctx->state = MORSE_PROTO_RECV_WRITE_DATA;
			if (ctx->usb->arm_bulk_out(ctx->usb_ctx, ctx->xfer_buf, (uint16_t)len)) {
				ctx->ep_out_busy = true;
			} else {
				ctx->stat_sdio_errors++;
				arm_cmd_out(ctx);
			}
		} else {
			ctx->stat_sdio_errors++;
			arm_cmd_out(ctx);
		}
		return;
	}

	if (ctx->state == MORSE_PROTO_RECV_WRITE_DATA) {
		if (xferred != ctx->cmd_len) {
			ctx->stat_sdio_errors++;
			arm_cmd_out(ctx);
			return;
		}
		ctx->state = MORSE_PROTO_EXEC_WRITE;
	}
}

void morse_usb_proto_on_bulk_in(morse_usb_proto_t *ctx, bool ok, uint32_t xferred)
{
	ctx->ep_in_busy = false;
	if (!ctx->configured) {
		return;
	}

	if (ok) {
		ctx->stat_usb_bytes += xferred;
	} else {
		ctx->stat_sdio_errors++;
	}

	if (ctx->state == MORSE_PROTO_WAIT_READ_IN) {
		maybe_recheck_sdio_irq(ctx);
		arm_cmd_out(ctx);
	}
}

void morse_usb_proto_on_int_in(morse_usb_proto_t *ctx, bool ok, uint32_t xferred)
{
	(void)ok;
	(void)xferred;
	ctx->int_in_busy = false;
}

void morse_usb_proto_notify_sdio_irq(morse_usb_proto_t *ctx)
{
	ctx->sdio_irq_pending = true;
}

void morse_usb_proto_poll(morse_usb_proto_t *ctx)
{
	if (!ctx->configured) {
		return;
	}

	/* Handle MM_WAKE / MM_BUSY powersave transitions while USB-suspended */
	if (ctx->usb_suspended) {
		if (ctx->sdio.card_ready) {
			if (ctx->sdio.chip_asleep && ctx->hal->get_busy(ctx->hal_ctx)) {
				sdio_morse_wake(&ctx->sdio);
				ctx->pending_async_wake_irq = true;
				trigger_remote_wakeup(ctx);
			} else if (!ctx->sdio.chip_asleep && ctx->pending_async_wake_irq) {
				trigger_remote_wakeup(ctx);
			} else if (!ctx->sdio.chip_asleep &&
				   !ctx->pending_async_wake_irq &&
				   !ctx->hal->get_busy(ctx->hal_ctx) &&
				   ctx->state == MORSE_PROTO_WAIT_CMD) {
				sdio_morse_sleep(&ctx->sdio);
			}
		}
		return;
	}

	switch (ctx->state) {
	case MORSE_PROTO_INIT_CARD:
		if (ctx->sdio.card_ready && sdio_morse_probe_alive(&ctx->sdio)) {
			dbg_printf("sdio: card alive across USB reset, skipping hard reset\n");
			ctx->hal->mask_sdio_irq(ctx->hal_ctx, false);
			ctx->sdio_irq_pending = false;
			ctx->irq_awaiting_host_ack = false;
			ctx->pending_async_wake_irq = false;
			if (ctx->hal->recheck_sdio_irq(ctx->hal_ctx)) {
				ctx->sdio_irq_pending = true;
			}
		} else {
			ctx->sdio_irq_pending = false;
			ctx->irq_awaiting_host_ack = false;
			ctx->pending_async_wake_irq = false;
			if (sdio_morse_card_init(&ctx->sdio) != SDIO_OK) {
				ctx->stat_sdio_errors++;
			}
		}
		arm_cmd_out(ctx);
		break;

	case MORSE_PROTO_EXEC_RESET:
		ctx->sdio_irq_pending = false;
		ctx->irq_awaiting_host_ack = false;
		ctx->pending_async_wake_irq = false;
		if (sdio_morse_card_init(&ctx->sdio) != SDIO_OK) {
			ctx->stat_sdio_errors++;
		}
		arm_cmd_out(ctx);
		break;

	case MORSE_PROTO_EXEC_READ: {
		sdio_morse_wake(&ctx->sdio);
		int err = sdio_morse_read(&ctx->sdio, ctx->cmd_addr, ctx->xfer_buf, ctx->cmd_len);
		if (err != SDIO_OK) {
			dbg_printf("usb: READ addr=%08x len=%u err=%d ready=%u\n",
				   (unsigned int)ctx->cmd_addr, (unsigned int)ctx->cmd_len, err,
				   (unsigned int)(ctx->sdio.card_ready ? 1U : 0U));
			ctx->stat_sdio_errors++;
			memset(ctx->xfer_buf, 0, ctx->cmd_len);
		} else {
			if (ctx->cmd_len > MORSE_USB_LED_MIN_XFER_LEN) {
				ctx->stat_rx_bytes += ctx->cmd_len;
			}
			if (!ctx->first_read_logged && ctx->cmd_len == 4U) {
				ctx->first_read_logged = true;
				dbg_printf("usb: first READ addr=%08x -> %08x\n",
					   (unsigned int)ctx->cmd_addr,
					   (unsigned int)read_le32(ctx->xfer_buf));
			}
		}
		ctx->state = MORSE_PROTO_WAIT_READ_IN;
		if (ctx->usb->send_bulk_in(ctx->usb_ctx, ctx->xfer_buf, (uint16_t)ctx->cmd_len)) {
			ctx->ep_in_busy = true;
		} else {
			ctx->stat_sdio_errors++;
			arm_cmd_out(ctx);
		}
		break;
	}

	case MORSE_PROTO_EXEC_WRITE: {
		sdio_morse_wake(&ctx->sdio);
		uint32_t prev_resets = ctx->sdio.hard_reset_count;
		int err = sdio_morse_write(&ctx->sdio, ctx->cmd_addr, ctx->xfer_buf, ctx->cmd_len);
		if (ctx->sdio.hard_reset_count != prev_resets) {
			ctx->hal->mask_sdio_irq(ctx->hal_ctx, false);
			ctx->sdio_irq_pending = false;
			ctx->irq_awaiting_host_ack = false;
			ctx->pending_async_wake_irq = false;
			if (ctx->sdio.card_ready && !ctx->sdio.chip_asleep) {
				if (ctx->hal->recheck_sdio_irq(ctx->hal_ctx)) {
					ctx->sdio_irq_pending = true;
				}
			}
		}
		if (err != SDIO_OK) {
			dbg_printf("usb: WRITE addr=%08x len=%u err=%d ready=%u\n",
				   (unsigned int)ctx->cmd_addr, (unsigned int)ctx->cmd_len, err,
				   (unsigned int)(ctx->sdio.card_ready ? 1U : 0U));
			ctx->stat_sdio_errors++;
		} else {
			if (ctx->cmd_len > MORSE_USB_LED_MIN_XFER_LEN) {
				ctx->stat_tx_bytes += ctx->cmd_len;
			}
		}
		maybe_recheck_sdio_irq(ctx);
		arm_cmd_out(ctx);
		break;
	}

	case MORSE_PROTO_UNCONFIGURED:
	case MORSE_PROTO_WAIT_CMD:
	case MORSE_PROTO_WAIT_READ_IN:
	case MORSE_PROTO_RECV_WRITE_DATA:
	default:
		break;
	}

	/* Forward SDIO IRQ wakeup packet over EP1 IN when active */
	if (ctx->sdio.card_ready &&
	    !ctx->sdio.chip_asleep &&
	    ctx->sdio_irq_pending &&
	    !ctx->int_in_busy) {
		ctx->sdio_irq_pending = false;
		memset(ctx->int_buf, 0, sizeof(ctx->int_buf));
		ctx->int_buf[0] = 0x01U;
		if (ctx->usb->send_int_in(ctx->usb_ctx, ctx->int_buf, MORSE_USB_INT_SIZE)) {
			ctx->int_in_busy = true;
			ctx->irq_awaiting_host_ack = true;
		} else {
			ctx->sdio_irq_pending = true;
		}
	}
}
