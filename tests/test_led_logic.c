/*
 * Host-native unit test suite for src/led_logic.c.
 */

#include "led_logic.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void step_1ms(led_ctrl_t *ctrl, const led_snapshot_t *snap, uint32_t *now_ms, uint32_t steps)
{
	for (uint32_t i = 0U; i < steps; i++) {
		(*now_ms)++;
		led_logic_tick(ctrl, snap, *now_ms);
	}
}

static void test_none_mode(void)
{
	led_ctrl_t ctrl;
	led_logic_init(&ctrl);

	led_snapshot_t snap = {
		.usb_configured  = true,
		.usb_suspended   = false,
		.usb_high_speed  = true,
		.sdio_powered    = true,
		.sdio_card_acked = true,
		.sdio_irq_active = true,
		.usb_bytes       = 100000U,
		.tx_bytes        = 100000U,
		.rx_bytes        = 100000U,
		.sdio_errors     = 5U,
	};

	for (uint32_t t = 0U; t < 2000U; t += 10U) {
		snap.usb_bytes += 4096U;
		snap.tx_bytes += 4096U;
		snap.rx_bytes += 4096U;
		led_logic_tick(&ctrl, &snap, t);
		assert(!led_logic_eval(&ctrl, LED_MODE_NONE,
				       LED_FLAG_ACT_WINK | LED_FLAG_FS_WARN | LED_FLAG_ERR_BLIP));
	}
	printf("PASS: test_none_mode\n");
}

static void test_usb_mode(void)
{
	led_ctrl_t ctrl;
	led_snapshot_t snap;
	memset(&snap, 0, sizeof(snap));
	led_logic_init(&ctrl);

	/* Unconfigured -> OFF at all phases */
	for (uint32_t t = 0U; t < 2500U; t += 50U) {
		led_logic_tick(&ctrl, &snap, t);
		assert(!led_logic_eval(&ctrl, LED_MODE_USB, LED_FLAG_FS_WARN | LED_FLAG_ACT_WINK));
	}

	/* Configured HS -> solid ON */
	snap.usb_configured = true;
	snap.usb_high_speed = true;
	for (uint32_t t = 2500U; t < 4500U; t += 50U) {
		led_logic_tick(&ctrl, &snap, t);
		assert(led_logic_eval(&ctrl, LED_MODE_USB, LED_FLAG_FS_WARN | LED_FLAG_ACT_WINK));
	}

	/* Configured FS without FS_WARN -> still solid ON */
	snap.usb_high_speed = false;
	for (uint32_t t = 4500U; t < 5500U; t += 50U) {
		led_logic_tick(&ctrl, &snap, t);
		assert(led_logic_eval(&ctrl, LED_MODE_USB, LED_FLAG_NONE));
	}

	/* Configured FS with FS_WARN -> double-blip 0..99, 200..299 every 1000 ms */
	for (uint32_t ms = 0U; ms < 1000U; ms += 50U) {
		uint32_t t = 6000U + ms;
		led_logic_tick(&ctrl, &snap, t);
		bool exp = (ms < 100U) || (ms >= 200U && ms < 300U);
		assert(led_logic_eval(&ctrl, LED_MODE_USB, LED_FLAG_FS_WARN) == exp);
	}

	/* Suspended -> 100 ms pulse every 2000 ms */
	snap.usb_high_speed = true;
	snap.usb_suspended = true;
	for (uint32_t ms = 0U; ms < 2000U; ms += 50U) {
		uint32_t t = 8000U + ms;
		led_logic_tick(&ctrl, &snap, t);
		assert(led_logic_eval(&ctrl, LED_MODE_USB, LED_FLAG_FS_WARN) == (ms < 100U));
	}

	/* ACT_WINK responds to usb_bytes only, NOT tx_bytes alone */
	snap.usb_suspended = false;
	uint32_t now = 10000U;
	led_logic_tick(&ctrl, &snap, now);
	assert(led_logic_eval(&ctrl, LED_MODE_USB, LED_FLAG_ACT_WINK));

	snap.tx_bytes += 512U;
	step_1ms(&ctrl, &snap, &now, 1U);
	assert(led_logic_eval(&ctrl, LED_MODE_USB, LED_FLAG_ACT_WINK));

	snap.usb_bytes += 512U;
	step_1ms(&ctrl, &snap, &now, 1U);
	assert(!led_logic_eval(&ctrl, LED_MODE_USB, LED_FLAG_ACT_WINK));

	/* After ACT_HOLD_MS passes without new usb_bytes, USB LED returns solid ON */
	step_1ms(&ctrl, &snap, &now, LED_ACT_HOLD_MS);
	assert(led_logic_eval(&ctrl, LED_MODE_USB, LED_FLAG_ACT_WINK));

	printf("PASS: test_usb_mode\n");
}

static void test_sdio_mode(void)
{
	led_ctrl_t ctrl;
	led_snapshot_t snap;
	memset(&snap, 0, sizeof(snap));
	led_logic_init(&ctrl);

	/* Powered off (even with card_acked hypothetically true) -> OFF */
	snap.sdio_powered = false;
	snap.sdio_card_acked = true;
	for (uint32_t t = 0U; t < 1500U; t += 100U) {
		led_logic_tick(&ctrl, &snap, t);
		assert(!led_logic_eval(&ctrl, LED_MODE_SDIO, LED_FLAG_ACT_WINK | LED_FLAG_ERR_BLIP));
	}

	/* Powered on, no ACK yet -> 1 Hz probing blink (0..499 ON, 500..999 OFF) */
	snap.sdio_powered = true;
	snap.sdio_card_acked = false;
	for (uint32_t ms = 0U; ms < 1000U; ms += 100U) {
		led_logic_tick(&ctrl, &snap, 2000U + ms);
		assert(led_logic_eval(&ctrl, LED_MODE_SDIO, LED_FLAG_ACT_WINK) == (ms < 500U));
	}

	/* Card ACKed -> solid ON */
	snap.sdio_card_acked = true;
	uint32_t now = 3000U;
	led_logic_tick(&ctrl, &snap, now);
	assert(led_logic_eval(&ctrl, LED_MODE_SDIO, LED_FLAG_ACT_WINK | LED_FLAG_ERR_BLIP));

	/* ACT_WINK ignores sub-threshold traffic and winks OFF once window reaches floor */
	snap.rx_bytes += 64U;
	step_1ms(&ctrl, &snap, &now, 1U);
	assert(led_logic_eval(&ctrl, LED_MODE_SDIO, LED_FLAG_ACT_WINK));

	snap.rx_bytes += LED_ACT_MIN_WINDOW_BYTES;
	step_1ms(&ctrl, &snap, &now, 1U);
	assert(!led_logic_eval(&ctrl, LED_MODE_SDIO, LED_FLAG_ACT_WINK));
	step_1ms(&ctrl, &snap, &now, LED_ACT_HOLD_MS);
	assert(led_logic_eval(&ctrl, LED_MODE_SDIO, LED_FLAG_ACT_WINK));

	/* ERR_BLIP overrides to 10 Hz stutter for LED_ERROR_HOLD_MS */
	snap.sdio_errors = 1U;
	now = 4000U;
	led_logic_tick(&ctrl, &snap, now);
	for (uint32_t ms = 0U; ms < LED_ERROR_HOLD_MS; ms++) {
		if (ms > 0U) {
			step_1ms(&ctrl, &snap, &now, 1U);
		}
		bool exp = ((now % 100U) < 50U);
		assert(led_logic_eval(&ctrl, LED_MODE_SDIO, LED_FLAG_ERR_BLIP) == exp);
		assert(led_logic_eval(&ctrl, LED_MODE_SDIO, LED_FLAG_NONE));
	}
	step_1ms(&ctrl, &snap, &now, 1U);
	assert(!led_logic_eval(&ctrl, LED_MODE_ERROR, LED_FLAG_NONE));
	assert(led_logic_eval(&ctrl, LED_MODE_SDIO, LED_FLAG_ERR_BLIP));

	printf("PASS: test_sdio_mode\n");
}

static uint32_t measure_toggles_2s(uint32_t bytes_per_ms, led_mode_t mode)
{
	led_ctrl_t ctrl;
	led_snapshot_t snap;
	memset(&snap, 0, sizeof(snap));
	led_logic_init(&ctrl);

	uint32_t now = 0U;
	led_logic_tick(&ctrl, &snap, now);

	bool prev = led_logic_eval(&ctrl, mode, LED_FLAG_NONE);
	uint32_t toggles = 0U;

	for (uint32_t ms = 1U; ms <= 2000U; ms++) {
		now = ms;
		snap.tx_bytes += bytes_per_ms;
		led_logic_tick(&ctrl, &snap, now);
		bool cur = led_logic_eval(&ctrl, mode, LED_FLAG_NONE);
		if (cur != prev) {
			toggles++;
			prev = cur;
		}
	}
	return toggles;
}

static void test_rate_scaled_blinking_and_wraparound(void)
{
	/* 1) Logarithmic half-period boundary checks across all 7 tiers */
	assert(led_rate_half_period_ms(0U) == 200U);
	assert(led_rate_half_period_ms(4095U) == 200U);
	assert(led_rate_half_period_ms(4096U) == 140U);
	assert(led_rate_half_period_ms(16383U) == 140U);
	assert(led_rate_half_period_ms(16384U) == 100U);
	assert(led_rate_half_period_ms(65535U) == 100U);
	assert(led_rate_half_period_ms(65536U) == 70U);
	assert(led_rate_half_period_ms(262143U) == 70U);
	assert(led_rate_half_period_ms(262144U) == 50U);
	assert(led_rate_half_period_ms(1048575U) == 50U);
	assert(led_rate_half_period_ms(1048576U) == 35U);
	assert(led_rate_half_period_ms(4194303U) == 35U);
	assert(led_rate_half_period_ms(4194304U) == 25U);
	assert(led_rate_half_period_ms(50000000U) == 25U);

	/* 2) Idle -> OFF; sub-threshold 64B stays OFF; >= floor burst -> ON for 45 ms -> OFF */
	led_ctrl_t ctrl;
	led_snapshot_t snap;
	memset(&snap, 0, sizeof(snap));
	led_logic_init(&ctrl);

	uint32_t now = 100U;
	led_logic_tick(&ctrl, &snap, now);
	assert(!led_logic_eval(&ctrl, LED_MODE_ACT, LED_FLAG_NONE));

	snap.tx_bytes += 64U;
	step_1ms(&ctrl, &snap, &now, 1U); /* now = 101 */
	assert(!led_logic_eval(&ctrl, LED_MODE_ACT, LED_FLAG_NONE));
	assert(!led_logic_eval(&ctrl, LED_MODE_TX, LED_FLAG_NONE));

	snap.tx_bytes += LED_ACT_MIN_WINDOW_BYTES;
	step_1ms(&ctrl, &snap, &now, 1U); /* now = 102 */
	assert(led_logic_eval(&ctrl, LED_MODE_ACT, LED_FLAG_NONE));
	assert(led_logic_eval(&ctrl, LED_MODE_TX, LED_FLAG_NONE));
	assert(!led_logic_eval(&ctrl, LED_MODE_RX, LED_FLAG_NONE));

	for (uint32_t i = 0U; i < LED_ACT_HOLD_MS - 1U; i++) {
		step_1ms(&ctrl, &snap, &now, 1U);
		assert(led_logic_eval(&ctrl, LED_MODE_ACT, LED_FLAG_NONE));
	}
	for (uint32_t i = 0U; i < 500U; i++) {
		step_1ms(&ctrl, &snap, &now, 1U);
		assert(!led_logic_eval(&ctrl, LED_MODE_ACT, LED_FLAG_NONE));
	}

	/* 3) Single 512 KiB burst -> ON, toggles OFF at 25 ms, ZERO ghost retrigger */
	snap.rx_bytes += 512U * 1024U;
	step_1ms(&ctrl, &snap, &now, 1U);
	assert(led_logic_eval(&ctrl, LED_MODE_ACT, LED_FLAG_NONE));
	assert(led_logic_eval(&ctrl, LED_MODE_RX, LED_FLAG_NONE));
	assert(!led_logic_eval(&ctrl, LED_MODE_TX, LED_FLAG_NONE));

	for (uint32_t i = 1U; i < 25U; i++) {
		step_1ms(&ctrl, &snap, &now, 1U);
		assert(led_logic_eval(&ctrl, LED_MODE_RX, LED_FLAG_NONE));
	}
	step_1ms(&ctrl, &snap, &now, 1U); /* 25 ms elapsed -> OFF */
	assert(!led_logic_eval(&ctrl, LED_MODE_RX, LED_FLAG_NONE));
	for (uint32_t i = 0U; i < 500U; i++) {
		step_1ms(&ctrl, &snap, &now, 1U);
		assert(!led_logic_eval(&ctrl, LED_MODE_RX, LED_FLAG_NONE));
		assert(!led_logic_eval(&ctrl, LED_MODE_ACT, LED_FLAG_NONE));
	}

	/* 4) Sustained throughput scaling: ~3 KiB/s < ~100 KiB/s < ~8 MiB/s capped at 20 Hz */
	uint32_t tog_low  = measure_toggles_2s(3U, LED_MODE_ACT);
	uint32_t tog_med  = measure_toggles_2s(100U, LED_MODE_ACT);
	uint32_t tog_high = measure_toggles_2s(8192U, LED_MODE_ACT);
	uint32_t tog_max  = measure_toggles_2s(32768U, LED_MODE_ACT);
	assert(tog_low >= 8U && tog_low <= 12U);
	assert(tog_med >= 24U && tog_med <= 32U);
	assert(tog_high >= 72U && tog_high <= 82U);
	assert(tog_low < tog_med && tog_med < tog_high);
	assert(tog_high == tog_max); /* Capped at 20 Hz (25 ms half-period) */

	/* 5) Stopping sustained traffic turns LED OFF within <= LED_ACT_HOLD_MS */
	led_logic_init(&ctrl);
	memset(&snap, 0, sizeof(snap));
	now = 0U;
	led_logic_tick(&ctrl, &snap, now);
	for (uint32_t i = 0U; i < 300U; i++) {
		snap.tx_bytes += 2048U;
		step_1ms(&ctrl, &snap, &now, 1U);
	}
	step_1ms(&ctrl, &snap, &now, LED_ACT_HOLD_MS);
	assert(!led_logic_eval(&ctrl, LED_MODE_ACT, LED_FLAG_NONE));

	/* 6) TX/RX independence + wrap-around on both now_ms and counters */
	led_logic_init(&ctrl);
	memset(&snap, 0, sizeof(snap));
	now = 0xFFFFFEC0U;
	snap.tx_bytes = 0xFFFFFF80U;
	snap.rx_bytes = 0xFFFFFFF0U;
	led_logic_tick(&ctrl, &snap, now);
	/* Settle initial baseline across two rate windows + hold before wrap */
	step_1ms(&ctrl, &snap, &now, 2U * LED_RATE_WINDOW_MS + LED_ACT_HOLD_MS + 3U);
	assert(now == 0xFFFFFFF0U);
	assert(!led_logic_eval(&ctrl, LED_MODE_ACT, LED_FLAG_NONE));
	for (uint32_t i = 0U; i < 40U; i++) {
		now++;
		if (i == 20U) {
			snap.tx_bytes += 256U; /* wraps past 0xFFFFFFFF */
		}
		led_logic_tick(&ctrl, &snap, now);
	}
	assert(led_logic_eval(&ctrl, LED_MODE_TX, LED_FLAG_NONE));
	assert(led_logic_eval(&ctrl, LED_MODE_ACT, LED_FLAG_NONE));
	assert(!led_logic_eval(&ctrl, LED_MODE_RX, LED_FLAG_NONE));
	step_1ms(&ctrl, &snap, &now, LED_ACT_HOLD_MS);
	assert(!led_logic_eval(&ctrl, LED_MODE_TX, LED_FLAG_NONE));

	/* Overflow rx_bytes too while TX stays idle */
	snap.rx_bytes += 64U; /* wraps past 0xFFFFFFFF, below window floor */
	step_1ms(&ctrl, &snap, &now, 1U);
	assert(!led_logic_eval(&ctrl, LED_MODE_RX, LED_FLAG_NONE));
	assert(!led_logic_eval(&ctrl, LED_MODE_TX, LED_FLAG_NONE));

	snap.rx_bytes += LED_ACT_MIN_WINDOW_BYTES;
	step_1ms(&ctrl, &snap, &now, 1U);
	assert(led_logic_eval(&ctrl, LED_MODE_RX, LED_FLAG_NONE));
	assert(!led_logic_eval(&ctrl, LED_MODE_TX, LED_FLAG_NONE));
	assert(led_logic_eval(&ctrl, LED_MODE_ACT, LED_FLAG_NONE));

	printf("PASS: test_rate_scaled_blinking_and_wraparound\n");
}

static void test_error_mode(void)
{
	led_ctrl_t ctrl;
	led_snapshot_t snap;
	memset(&snap, 0, sizeof(snap));
	led_logic_init(&ctrl);

	uint32_t now = 0U;
	led_logic_tick(&ctrl, &snap, now);
	assert(!led_logic_eval(&ctrl, LED_MODE_ERROR, LED_FLAG_NONE));

	/* First error at t = 0 -> latched ON for 600 ms */
	snap.sdio_errors = 1U;
	led_logic_tick(&ctrl, &snap, now);
	assert(led_logic_eval(&ctrl, LED_MODE_ERROR, LED_FLAG_NONE));

	step_1ms(&ctrl, &snap, &now, 599U);
	assert(led_logic_eval(&ctrl, LED_MODE_ERROR, LED_FLAG_NONE));
	step_1ms(&ctrl, &snap, &now, 1U); /* now = 600 */
	assert(!led_logic_eval(&ctrl, LED_MODE_ERROR, LED_FLAG_NONE));

	/* Error at t = 1000, second error at t = 1300 -> extends hold until t = 1900 */
	now = 1000U;
	snap.sdio_errors = 2U;
	led_logic_tick(&ctrl, &snap, now);
	step_1ms(&ctrl, &snap, &now, 300U); /* now = 1300 */
	assert(led_logic_eval(&ctrl, LED_MODE_ERROR, LED_FLAG_NONE));

	snap.sdio_errors = 3U;
	led_logic_tick(&ctrl, &snap, now);
	step_1ms(&ctrl, &snap, &now, 599U); /* now = 1899 */
	assert(led_logic_eval(&ctrl, LED_MODE_ERROR, LED_FLAG_NONE));
	step_1ms(&ctrl, &snap, &now, 1U); /* now = 1900 */
	assert(!led_logic_eval(&ctrl, LED_MODE_ERROR, LED_FLAG_NONE));

	printf("PASS: test_error_mode\n");
}

static void test_sdio_irq_mode(void)
{
	led_ctrl_t ctrl;
	led_snapshot_t snap;
	memset(&snap, 0, sizeof(snap));
	led_logic_init(&ctrl);

	uint32_t now = 100U;
	led_logic_tick(&ctrl, &snap, now);
	assert(!led_logic_eval(&ctrl, LED_MODE_SDIO_IRQ, LED_FLAG_NONE));

	/* Brief 1 ms IRQ pulse stretches ON for LED_IRQ_HOLD_MS (30 ms) */
	snap.sdio_irq_active = true;
	step_1ms(&ctrl, &snap, &now, 1U); /* now = 101 */
	assert(led_logic_eval(&ctrl, LED_MODE_SDIO_IRQ, LED_FLAG_NONE));

	snap.sdio_irq_active = false;
	step_1ms(&ctrl, &snap, &now, LED_IRQ_HOLD_MS - 1U); /* now = 130 */
	assert(led_logic_eval(&ctrl, LED_MODE_SDIO_IRQ, LED_FLAG_NONE));
	step_1ms(&ctrl, &snap, &now, 1U); /* now = 131 */
	assert(!led_logic_eval(&ctrl, LED_MODE_SDIO_IRQ, LED_FLAG_NONE));

	/* Sustained IRQ stays ON >100 ms, then turns OFF 30 ms after deassertion */
	snap.sdio_irq_active = true;
	step_1ms(&ctrl, &snap, &now, 120U);
	assert(led_logic_eval(&ctrl, LED_MODE_SDIO_IRQ, LED_FLAG_NONE));

	snap.sdio_irq_active = false;
	step_1ms(&ctrl, &snap, &now, LED_IRQ_HOLD_MS - 1U);
	assert(led_logic_eval(&ctrl, LED_MODE_SDIO_IRQ, LED_FLAG_NONE));
	step_1ms(&ctrl, &snap, &now, 1U);
	assert(!led_logic_eval(&ctrl, LED_MODE_SDIO_IRQ, LED_FLAG_NONE));

	printf("PASS: test_sdio_irq_mode\n");
}

static void test_status_composite_mode(void)
{
	led_ctrl_t ctrl;
	led_snapshot_t snap;
	memset(&snap, 0, sizeof(snap));
	led_logic_init(&ctrl);

	/* 1) Unconfigured -> 2 Hz (250 ms half-period) */
	for (uint32_t ms = 0U; ms < 1000U; ms += 50U) {
		led_logic_tick(&ctrl, &snap, ms);
		bool exp = ((ms % 500U) < 250U);
		assert(led_logic_eval(&ctrl, LED_MODE_STATUS,
				      LED_FLAG_FS_WARN | LED_FLAG_ERR_BLIP) == exp);
	}

	/* 2) Suspended -> 100 ms pulse per 2000 ms */
	snap.usb_configured = true;
	snap.usb_high_speed = true;
	snap.usb_suspended = true;
	for (uint32_t ms = 0U; ms < 2000U; ms += 50U) {
		led_logic_tick(&ctrl, &snap, 2000U + ms);
		assert(led_logic_eval(&ctrl, LED_MODE_STATUS,
				      LED_FLAG_FS_WARN | LED_FLAG_ERR_BLIP) == (ms < 100U));
	}

	/* 3) USB-only HS -> 0.5 Hz heartbeat (1000 ms half-period) */
	snap.usb_suspended = false;
	for (uint32_t ms = 0U; ms < 2000U; ms += 100U) {
		led_logic_tick(&ctrl, &snap, 4000U + ms);
		assert(led_logic_eval(&ctrl, LED_MODE_STATUS, LED_FLAG_FS_WARN) == (ms < 1000U));
	}

	/* 4) USB-only FS with FS_WARN -> double-blip */
	snap.usb_high_speed = false;
	for (uint32_t ms = 0U; ms < 1000U; ms += 50U) {
		led_logic_tick(&ctrl, &snap, 6000U + ms);
		bool exp = (ms < 100U) || (ms >= 200U && ms < 300U);
		assert(led_logic_eval(&ctrl, LED_MODE_STATUS, LED_FLAG_FS_WARN) == exp);
		assert(led_logic_eval(&ctrl, LED_MODE_STATUS, LED_FLAG_NONE) == (ms < 1000U));
	}

	/* 5) SDIO connected -> solid ON + wink-off on data + error stutter with ERR_BLIP */
	snap.usb_high_speed = true;
	snap.sdio_powered = true;
	snap.sdio_card_acked = true;
	uint32_t now = 8000U;
	led_logic_tick(&ctrl, &snap, now);
	assert(led_logic_eval(&ctrl, LED_MODE_STATUS, LED_FLAG_FS_WARN | LED_FLAG_ERR_BLIP));

	snap.tx_bytes += 256U;
	step_1ms(&ctrl, &snap, &now, 1U);
	assert(!led_logic_eval(&ctrl, LED_MODE_STATUS, LED_FLAG_ERR_BLIP));
	step_1ms(&ctrl, &snap, &now, LED_ACT_HOLD_MS);
	assert(led_logic_eval(&ctrl, LED_MODE_STATUS, LED_FLAG_ERR_BLIP));

	snap.sdio_errors = 1U;
	now = 9000U;
	led_logic_tick(&ctrl, &snap, now);
	for (uint32_t ms = 0U; ms < LED_ERROR_HOLD_MS; ms += 25U) {
		led_logic_tick(&ctrl, &snap, now + ms);
		bool exp = (((now + ms) % 100U) < 50U);
		assert(led_logic_eval(&ctrl, LED_MODE_STATUS, LED_FLAG_ERR_BLIP) == exp);
		assert(led_logic_eval(&ctrl, LED_MODE_STATUS, LED_FLAG_NONE));
	}

	printf("PASS: test_status_composite_mode\n");
}

int main(void)
{
	test_none_mode();
	test_usb_mode();
	test_sdio_mode();
	test_rate_scaled_blinking_and_wraparound();
	test_error_mode();
	test_sdio_irq_mode();
	test_status_composite_mode();
	printf("All led_logic tests passed.\n");
	return 0;
}
