/*
 * Hardware-independent LED state evaluation and logarithmic rate-scaled blinking.
 */

#include "led_logic.h"

#include <string.h>

#define RATE_WIN_BYTES_CAP 0x0FFFFFFFU

static void advance_blink_phase(led_rate_chan_t *ch, uint32_t dt_ms, uint32_t half_period)
{
	ch->phase_ms += dt_ms;
	if (ch->phase_ms < half_period) {
		return;
	}

	if (ch->blink_on) {
		ch->blink_on = false;
		ch->phase_ms = 0U;
	} else if (ch->active_hold_ms >= LED_ACT_RETRIGGER_MIN_HOLD_MS) {
		ch->blink_on = true;
		ch->phase_ms = 0U;
	}
}

static void rate_chan_update(led_rate_chan_t *ch, uint32_t counter, uint32_t dt_ms)
{
	uint32_t delta = counter - ch->prev_counter;

	ch->prev_counter = counter;

	if (dt_ms >= 2U * LED_RATE_WINDOW_MS) {
		ch->last_win_bps = 0U;
		ch->win_bytes = 0U;
		ch->win_elapsed_ms = 0U;
	} else {
		ch->win_elapsed_ms += dt_ms;
		while (ch->win_elapsed_ms >= LED_RATE_WINDOW_MS) {
			ch->last_win_bps = ch->win_bytes << 3;
			ch->win_bytes = 0U;
			ch->win_elapsed_ms -= LED_RATE_WINDOW_MS;
		}
	}

	if (delta >= RATE_WIN_BYTES_CAP - ch->win_bytes) {
		ch->win_bytes = RATE_WIN_BYTES_CAP;
	} else {
		ch->win_bytes += delta;
	}

	uint32_t cur_bps = ch->win_bytes << 3;
	uint32_t eff_bps = (cur_bps > ch->last_win_bps) ? cur_bps : ch->last_win_bps;
	uint32_t half_period = led_rate_half_period_ms(eff_bps);
	bool active_delta = (delta > 0U) && (eff_bps >= (LED_ACT_MIN_WINDOW_BYTES << 3));

	if (active_delta) {
		if (ch->active_hold_ms == 0U) {
			ch->blink_on = true;
			ch->phase_ms = 0U;
			ch->active_hold_ms = LED_ACT_HOLD_MS;
		} else {
			ch->active_hold_ms = LED_ACT_HOLD_MS;
			advance_blink_phase(ch, dt_ms, half_period);
		}
	} else if (ch->active_hold_ms > 0U) {
		if (dt_ms >= ch->active_hold_ms) {
			ch->active_hold_ms = 0U;
			ch->blink_on = false;
			ch->phase_ms = 0U;
		} else {
			ch->active_hold_ms -= dt_ms;
			advance_blink_phase(ch, dt_ms, half_period);
		}
	}
}

static bool suspend_pulse(uint32_t now_ms)
{
	return (now_ms % 2000U) < 100U;
}

static bool fs_warn_pattern(uint32_t now_ms)
{
	uint32_t t = now_ms % 1000U;

	return (t < 100U) || (t >= 200U && t < 300U);
}

static bool err_stutter(uint32_t now_ms)
{
	return (now_ms % 100U) < 50U;
}

void led_logic_init(led_ctrl_t *ctrl)
{
	memset(ctrl, 0, sizeof(*ctrl));
}

uint32_t led_rate_half_period_ms(uint32_t bytes_per_sec)
{
	if (bytes_per_sec < 4096U) {
		return 200U; /* ~2.5 Hz */
	}
	if (bytes_per_sec < 16384U) {
		return 140U; /* ~3.6 Hz */
	}
	if (bytes_per_sec < 65536U) {
		return 100U; /* 5.0 Hz */
	}
	if (bytes_per_sec < 262144U) {
		return 70U; /* ~7.1 Hz */
	}
	if (bytes_per_sec < 1048576U) {
		return 50U; /* 10.0 Hz */
	}
	if (bytes_per_sec < 4194304U) {
		return 35U; /* ~14.3 Hz */
	}
	return 25U; /* 20.0 Hz visual cap */
}

void led_logic_tick(led_ctrl_t *ctrl, const led_snapshot_t *snap, uint32_t now_ms)
{
	uint32_t dt_ms = ctrl->initialized ? (uint32_t)(now_ms - ctrl->last_ms) : 0U;

	ctrl->initialized = true;
	ctrl->last_ms = now_ms;
	ctrl->now_ms = now_ms;
	ctrl->snap = *snap;

	rate_chan_update(&ctrl->ch_usb, snap->usb_bytes, dt_ms);
	rate_chan_update(&ctrl->ch_sdio, (uint32_t)(snap->tx_bytes + snap->rx_bytes), dt_ms);
	rate_chan_update(&ctrl->ch_tx, snap->tx_bytes, dt_ms);
	rate_chan_update(&ctrl->ch_rx, snap->rx_bytes, dt_ms);

	if ((uint32_t)(snap->sdio_errors - ctrl->prev_errors) > 0U) {
		ctrl->prev_errors = snap->sdio_errors;
		ctrl->err_hold_ms = LED_ERROR_HOLD_MS;
	} else if (ctrl->err_hold_ms > 0U) {
		ctrl->err_hold_ms = (dt_ms >= ctrl->err_hold_ms)
					? 0U
					: (ctrl->err_hold_ms - dt_ms);
	}

	if (snap->sdio_irq_active) {
		ctrl->irq_hold_ms = LED_IRQ_HOLD_MS;
	} else if (ctrl->irq_hold_ms > 0U) {
		ctrl->irq_hold_ms = (dt_ms >= ctrl->irq_hold_ms)
					? 0U
					: (ctrl->irq_hold_ms - dt_ms);
	}
}

bool led_logic_eval(const led_ctrl_t *ctrl, led_mode_t mode, uint8_t flags)
{
	const led_snapshot_t *s = &ctrl->snap;
	uint32_t now_ms = ctrl->now_ms;

	switch (mode) {
	case LED_MODE_NONE:
		return false;

	case LED_MODE_STATUS:
		if (!s->usb_configured) {
			return (now_ms % 500U) < 250U;
		}
		if (s->usb_suspended) {
			return suspend_pulse(now_ms);
		}
		if (s->sdio_powered && s->sdio_card_acked) {
			if ((flags & LED_FLAG_ERR_BLIP) != 0U && ctrl->err_hold_ms > 0U) {
				return err_stutter(now_ms);
			}
			return !ctrl->ch_sdio.blink_on;
		}
		if ((flags & LED_FLAG_FS_WARN) != 0U && !s->usb_high_speed) {
			return fs_warn_pattern(now_ms);
		}
		return (now_ms % 2000U) < 1000U;

	case LED_MODE_USB: {
		if (!s->usb_configured) {
			return false;
		}
		if (s->usb_suspended) {
			return suspend_pulse(now_ms);
		}
		bool base = ((flags & LED_FLAG_FS_WARN) != 0U && !s->usb_high_speed)
				? fs_warn_pattern(now_ms)
				: true;
		if ((flags & LED_FLAG_ACT_WINK) != 0U && ctrl->ch_usb.blink_on) {
			return false;
		}
		return base;
	}

	case LED_MODE_SDIO:
		if (!s->sdio_powered) {
			return false;
		}
		if (!s->sdio_card_acked) {
			return (now_ms % 1000U) < 500U;
		}
		if ((flags & LED_FLAG_ERR_BLIP) != 0U && ctrl->err_hold_ms > 0U) {
			return err_stutter(now_ms);
		}
		if ((flags & LED_FLAG_ACT_WINK) != 0U && ctrl->ch_sdio.blink_on) {
			return false;
		}
		return true;

	case LED_MODE_ACT:
		return ctrl->ch_sdio.blink_on;

	case LED_MODE_TX:
		return ctrl->ch_tx.blink_on;

	case LED_MODE_RX:
		return ctrl->ch_rx.blink_on;

	case LED_MODE_ERROR:
		return ctrl->err_hold_ms > 0U;

	case LED_MODE_SDIO_IRQ:
		return s->sdio_irq_active || ctrl->irq_hold_ms > 0U;

	default:
		return false;
	}
}
