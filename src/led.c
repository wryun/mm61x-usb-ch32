/*
 * Compile-time configured GPIO LED driver backed by led_logic.
 */

#include "led.h"

#include "ch32v30x.h"
#include "led_config.h"
#include "led_logic.h"

#if LED_ENABLED

typedef struct {
	GPIO_TypeDef *port;
	uint8_t       pin;
	bool          active_low;
	led_mode_t    mode;
	uint8_t       flags;
} led_hw_cfg_t;

static const led_hw_cfg_t g_leds[] = {
	BOARD_LED_CONFIG_LIST
};

#define NUM_LEDS (sizeof(g_leds) / sizeof(g_leds[0]))

static led_ctrl_t g_led_ctrl;
static uint32_t g_led_last_ms;
static bool g_led_polled;

static inline void led_write_hw(const led_hw_cfg_t *cfg, bool on)
{
	bool pin_high = (on != cfg->active_low);

	if (pin_high) {
		cfg->port->BSHR = 1U << cfg->pin;
	} else {
		cfg->port->BCR = 1U << cfg->pin;
	}
}

void led_init(void)
{
	led_logic_init(&g_led_ctrl);
	g_led_last_ms = 0U;
	g_led_polled = false;

	for (size_t i = 0U; i < NUM_LEDS; i++) {
		led_write_hw(&g_leds[i], false);
		gpio_config_pin(g_leds[i].port, g_leds[i].pin, GPIO_MODE_OUT_PP_2M);
	}
}

void led_poll(const morse_usb_proto_t *proto, uint32_t now_ms)
{
	if (g_led_polled && now_ms == g_led_last_ms) {
		return;
	}
	g_led_polled = true;
	g_led_last_ms = now_ms;

	led_snapshot_t snap = {
		.usb_configured  = proto->configured,
		.usb_suspended   = proto->usb_suspended,
		.usb_high_speed  = (proto->bulk_mps >= 512U),
		.sdio_powered    = proto->sdio.powered,
		.sdio_card_acked = proto->sdio.card_ready,
		.sdio_irq_active = proto->sdio_irq_pending,
		.usb_bytes       = proto->stat_usb_bytes,
		.tx_bytes        = proto->stat_tx_bytes,
		.rx_bytes        = proto->stat_rx_bytes,
		.sdio_errors     = proto->stat_sdio_errors,
	};

	led_logic_tick(&g_led_ctrl, &snap, now_ms);

	for (size_t i = 0U; i < NUM_LEDS; i++) {
		bool on = led_logic_eval(&g_led_ctrl, g_leds[i].mode, g_leds[i].flags);
		led_write_hw(&g_leds[i], on);
	}
}

#else

void led_init(void)
{
}

void led_poll(const morse_usb_proto_t *proto, uint32_t now_ms)
{
	(void)proto;
	(void)now_ms;
}

#endif /* LED_ENABLED */
