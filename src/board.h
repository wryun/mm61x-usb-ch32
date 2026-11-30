/*
 * Board support for nanoCH32V305 v1.1 (CH32V305RBT6) with MM6108 GPIOs.
 */

#ifndef BOARD_H_
#define BOARD_H_

#include <stdbool.h>
#include <stdint.h>

#define BOARD_SYSCLK_HZ      144000000U
#define BOARD_UART_BAUD      115200U

/* PB0: active-LOW open-drain RESET_N for attached MM6108 module */
#define BOARD_RESET_PIN      0U

/* PB1: push-pull MM_WAKE output (HIGH = keep MM6108 awake, LOW = allow sleep) */
#define BOARD_WAKE_PIN       1U

/* PB2: MM_BUSY input with internal pull-down (MM6108 -> host wake/busy indicator) */
#define BOARD_BUSY_PIN       2U

#ifndef BOARD_BUSY_ACTIVE_LOW
#define BOARD_BUSY_ACTIVE_LOW 0
#endif

/* PA9: USART1_TX debug console */
#define BOARD_UART_TX_PIN    9U

void board_init(void);
uint32_t board_hclk_hz(void);
void board_set_hclk_div2(bool div2);

uint32_t tusb_time_millis_api(void);
uint32_t board_millis(void);
void board_delay_ms(uint32_t ms);
void board_delay_us(uint32_t us);

void board_set_card_reset(bool asserted);
void board_set_mm_wake(bool high);
bool board_get_mm_busy(void);
void board_uart_putc(char ch);

void board_read_uid(uint32_t uid[3]);

#endif /* BOARD_H_ */
