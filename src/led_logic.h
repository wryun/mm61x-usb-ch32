/*
 * Hardware-independent LED state evaluation and logarithmic rate-scaled blinking.
 */

#ifndef LED_LOGIC_H_
#define LED_LOGIC_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
	LED_MODE_NONE = 0,
	LED_MODE_STATUS,   /* Composite single-LED status (USB + SDIO + Act + Err) */
	LED_MODE_USB,      /* USB link state (solid HS, FS warn, suspend pulse) */
	LED_MODE_SDIO,     /* SDIO link state (probing blink, card ACK solid) */
	LED_MODE_ACT,      /* Rate-scaled combined SDIO TX + RX data activity */
	LED_MODE_TX,       /* Rate-scaled host -> card SDIO write activity */
	LED_MODE_RX,       /* Rate-scaled card -> host SDIO read activity */
	LED_MODE_ERROR,    /* Latched SDIO/protocol error indicator */
	LED_MODE_SDIO_IRQ, /* Stretched SDIO DAT1 interrupt indicator */
} led_mode_t;

#define LED_FLAG_NONE     0U
#define LED_FLAG_ACT_WINK (1U << 0) /* Overlay rate-scaled wink-off activity */
#define LED_FLAG_FS_WARN  (1U << 1) /* Double-blip warning if USB enumerated at FS */
#define LED_FLAG_ERR_BLIP (1U << 2) /* 10 Hz error stutter override while latched */

#define LED_RATE_WINDOW_MS            128U
#define LED_ACT_HOLD_MS               45U
#define LED_ACT_RETRIGGER_MIN_HOLD_MS 20U
#define LED_ERROR_HOLD_MS             600U
#define LED_IRQ_HOLD_MS               30U

#ifndef LED_ACT_MIN_WINDOW_BYTES
#define LED_ACT_MIN_WINDOW_BYTES      256U
#endif

typedef struct {
	bool     usb_configured;
	bool     usb_suspended;
	bool     usb_high_speed;
	bool     sdio_powered;
	bool     sdio_card_acked;
	bool     sdio_irq_active;
	uint32_t usb_bytes;
	uint32_t tx_bytes;
	uint32_t rx_bytes;
	uint32_t sdio_errors;
} led_snapshot_t;

typedef struct {
	uint32_t prev_counter;
	uint32_t win_bytes;
	uint32_t last_win_bps;
	uint32_t win_elapsed_ms;
	uint32_t active_hold_ms;
	uint32_t phase_ms;
	bool     blink_on;
} led_rate_chan_t;

typedef struct {
	bool            initialized;
	uint32_t        last_ms;
	uint32_t        now_ms;
	led_snapshot_t  snap;
	led_rate_chan_t ch_usb;
	led_rate_chan_t ch_sdio;
	led_rate_chan_t ch_tx;
	led_rate_chan_t ch_rx;
	uint32_t        prev_errors;
	uint32_t        err_hold_ms;
	uint32_t        irq_hold_ms;
} led_ctrl_t;

void led_logic_init(led_ctrl_t *ctrl);
uint32_t led_rate_half_period_ms(uint32_t bytes_per_sec);
void led_logic_tick(led_ctrl_t *ctrl, const led_snapshot_t *snap, uint32_t now_ms);
bool led_logic_eval(const led_ctrl_t *ctrl, led_mode_t mode, uint8_t flags);

#ifdef __cplusplus
}
#endif

#endif /* LED_LOGIC_H_ */
