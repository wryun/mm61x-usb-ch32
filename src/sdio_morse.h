/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Autonomous MM6108 SDIO bus layer (card init, 64 KiB window cache,
 * CMD52/CMD53 transfer, bus_double_read workaround, and MM_WAKE/MM_BUSY sleep/wake).
 * Register layout and bus protocol derived from MorseMicro/morse_driver (sdio.c,
 * Copyright 2017-2023 Morse Micro, GPL-2.0-or-later).
 */

#ifndef SDIO_MORSE_H_
#define SDIO_MORSE_H_

#include <stdbool.h>
#include <stdint.h>

#include "sdio_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MORSE_REG_ADDRESS_BASE          0x10000U
#define MORSE_REG_ADDRESS_WINDOW_0      MORSE_REG_ADDRESS_BASE
#define MORSE_REG_ADDRESS_WINDOW_1      (MORSE_REG_ADDRESS_BASE + 1U)
#define MORSE_REG_ADDRESS_CONFIG        (MORSE_REG_ADDRESS_BASE + 2U)

#define MORSE_SDIO_RW_ADDR_BOUNDARY_MASK 0xFFFF0000U

#define MORSE_CONFIG_ACCESS_1BYTE       0U
#define MORSE_CONFIG_ACCESS_2BYTE       1U
#define MORSE_CONFIG_ACCESS_4BYTE       2U

#define MORSE_SDIO_BASE_ADDR_UNSET      0xFFFFFFFFU

#define MM6108_REG_RESET                0x10054050U
#define MM6108_REG_RESET_VALUE          0x0000DEADU

#define SDIO_BLOCK_SIZE                 512U
#define MM6108_WARM_BOOT_TIME_MS        20U

typedef struct {
	const sdio_hal_ops_t *hal;
	void *hal_ctx;
	bool enable_hs;

	bool powered;
	bool card_ready;
	bool chip_asleep;
	bool high_speed_active;

	uint32_t rca;
	uint32_t func1_base;
	uint32_t func2_base;
	uint32_t hard_reset_count;
} sdio_morse_t;

void sdio_morse_init(sdio_morse_t *sm, const sdio_hal_ops_t *hal, void *hal_ctx, bool enable_hs);
void sdio_morse_reset_base_addr(sdio_morse_t *sm);

int sdio_morse_card_init(sdio_morse_t *sm);
bool sdio_morse_probe_alive(sdio_morse_t *sm);
void sdio_morse_hard_reset(sdio_morse_t *sm);

int sdio_morse_read(sdio_morse_t *sm, uint32_t addr, uint8_t *data, uint32_t len);
int sdio_morse_write(sdio_morse_t *sm, uint32_t addr, const uint8_t *data, uint32_t len);

void sdio_morse_sleep(sdio_morse_t *sm);
void sdio_morse_wake(sdio_morse_t *sm);

#ifdef __cplusplus
}
#endif

#endif /* SDIO_MORSE_H_ */
