/*
 * Compile-time LED pin & behavior configuration for ch32-usb-morse.
 *
 * Select a preset via `make LED_PRESET=...` or define BOARD_LED_CONFIG_LIST
 * directly. Each entry is:
 *   LED_ENTRY(port, pin, active_low, mode, flags)
 *
 * Pin selection notes for nanoCH32V305 (CH32V305RBT6):
 *   - Safe general-purpose 3.3V GPIOs: PA0..PA7 (PA3 = onboard D1 active-LOW),
 *     PB8..PB9, PB11..PB15, PC0..PC7 (PB0=RESET_N, PB1=MM_WAKE, PB10=MM_BUSY).
 *   - Avoid PA13/PA14/PA15/PB3/PB4 (SWD/JTAG) and PC13..PC15 (3 mA RTC domain).
 */

#ifndef LED_CONFIG_H_
#define LED_CONFIG_H_

#include "led_logic.h"

#define LED_PRESET_NONE   0  /* Disable all LEDs */
#define LED_PRESET_SINGLE 1  /* Default: onboard PA3 composite STATUS + FS/err */
#define LED_PRESET_DUAL   2  /* Ethernet-style: PA3 USB(wink) + PA4 SDIO(wink) */
#define LED_PRESET_TRIPLE 3  /* 3 LEDs: PA3 USB + PA4 SDIO + PA5 Data Activity */
#define LED_PRESET_DEBUG  4  /* 5 LEDs: USB + SDIO + TX + RX + ERROR */
#define LED_PRESET_PUCK_FGH100MH 5 /* 3 LEDs (FGH100M-H Puck PCB): PA3 USB + PA4 SDIO + PA5 ACT (all active-HIGH) */
#define LED_PRESET_CUSTOM 99 /* Edit the CUSTOM block below for your wiring */

#ifndef LED_PRESET
#define LED_PRESET LED_PRESET_SINGLE
#endif

#define LED_ENTRY(port_, pin_, active_low_, mode_, flags_) \
	{ (port_), (pin_), (active_low_), (mode_), (flags_) }

#ifndef BOARD_LED_CONFIG_LIST

#if LED_PRESET == LED_PRESET_NONE
#define LED_ENABLED 0

#elif LED_PRESET == LED_PRESET_SINGLE
#define BOARD_LED_CONFIG_LIST \
	LED_ENTRY(GPIOA, 3U, true, LED_MODE_STATUS, LED_FLAG_FS_WARN | LED_FLAG_ERR_BLIP)

#elif LED_PRESET == LED_PRESET_DUAL
#define BOARD_LED_CONFIG_LIST \
	LED_ENTRY(GPIOA, 3U, true,  LED_MODE_USB,  LED_FLAG_ACT_WINK | LED_FLAG_FS_WARN), \
	LED_ENTRY(GPIOA, 4U, false, LED_MODE_SDIO, LED_FLAG_ACT_WINK)

#elif LED_PRESET == LED_PRESET_TRIPLE
#define BOARD_LED_CONFIG_LIST \
	LED_ENTRY(GPIOA, 3U, true,  LED_MODE_USB,  LED_FLAG_FS_WARN), \
	LED_ENTRY(GPIOA, 4U, false, LED_MODE_SDIO, LED_FLAG_NONE),    \
	LED_ENTRY(GPIOA, 5U, false, LED_MODE_ACT,  LED_FLAG_NONE)

#elif LED_PRESET == LED_PRESET_PUCK_FGH100MH
#define BOARD_LED_CONFIG_LIST \
	LED_ENTRY(GPIOA, 3U, false, LED_MODE_USB,  LED_FLAG_FS_WARN), \
	LED_ENTRY(GPIOA, 4U, false, LED_MODE_SDIO, LED_FLAG_NONE),    \
	LED_ENTRY(GPIOA, 5U, false, LED_MODE_ACT,  LED_FLAG_NONE)

#elif LED_PRESET == LED_PRESET_DEBUG
#define BOARD_LED_CONFIG_LIST \
	LED_ENTRY(GPIOA, 3U, true,  LED_MODE_USB,   LED_FLAG_FS_WARN), \
	LED_ENTRY(GPIOA, 4U, false, LED_MODE_SDIO,  LED_FLAG_NONE),    \
	LED_ENTRY(GPIOA, 5U, false, LED_MODE_TX,    LED_FLAG_NONE),    \
	LED_ENTRY(GPIOA, 6U, false, LED_MODE_RX,    LED_FLAG_NONE),    \
	LED_ENTRY(GPIOA, 7U, false, LED_MODE_ERROR, LED_FLAG_NONE)

#elif LED_PRESET == LED_PRESET_CUSTOM
#define BOARD_LED_CONFIG_LIST \
	LED_ENTRY(GPIOA, 3U, true,  LED_MODE_USB,      LED_FLAG_FS_WARN),  \
	LED_ENTRY(GPIOA, 4U, false, LED_MODE_SDIO,     LED_FLAG_ACT_WINK), \
	LED_ENTRY(GPIOA, 5U, false, LED_MODE_SDIO_IRQ, LED_FLAG_NONE),     \
	LED_ENTRY(GPIOA, 6U, false, LED_MODE_ERROR,    LED_FLAG_NONE)

#else
#error "Unknown LED_PRESET value in led_config.h"
#endif

#endif /* BOARD_LED_CONFIG_LIST */

#ifndef LED_ENABLED
#define LED_ENABLED 1
#endif

#endif /* LED_CONFIG_H_ */
