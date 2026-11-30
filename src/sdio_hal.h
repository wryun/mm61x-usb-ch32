/*
 * CH32V305 SDIO + DMA2 Channel 4 hardware abstraction layer.
 */

#ifndef SDIO_HAL_H_
#define SDIO_HAL_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
	SDIO_OK = 0,
	SDIO_ERR_CMD_TIMEOUT = -1,
	SDIO_ERR_CMD_CRC     = -2,
	SDIO_ERR_DAT_TIMEOUT = -3,
	SDIO_ERR_DAT_CRC     = -4,
	SDIO_ERR_DAT_OTHER   = -5,
	SDIO_ERR_CARD_INIT   = -6,
	SDIO_ERR_INVALID_ARG = -7,
} sdio_err_t;

typedef enum {
	SDIO_RESP_NONE = 0,
	SDIO_RESP_SHORT_CRC,
	SDIO_RESP_SHORT_NOCRC,
} sdio_resp_type_t;

typedef struct {
	bool     (*has_dctrl2)(void *ctx);
	void     (*set_reset)(void *ctx, bool asserted);
	void     (*set_wake)(void *ctx, bool high);
	bool     (*get_busy)(void *ctx);
	void     (*set_power)(void *ctx, bool on);
	void     (*set_clock_en)(void *ctx, bool enable);
	void     (*set_bus_width)(void *ctx, bool four_bit, bool high_speed);
	void     (*set_clock)(void *ctx, uint32_t hz);
	void     (*delay_ms)(void *ctx, uint32_t ms);
	uint32_t (*millis)(void *ctx);
	int      (*send_cmd)(void *ctx, uint8_t cmd_idx, uint32_t arg,
			     sdio_resp_type_t resp_type, uint32_t *resp_out);
	int      (*cmd53_read)(void *ctx, uint32_t arg, uint16_t blksz,
			       bool block_mode, uint32_t total_len,
			       uint8_t *buf, uint32_t *resp_out);
	int      (*cmd53_write)(void *ctx, uint32_t arg, uint16_t blksz,
				bool block_mode, uint32_t total_len,
				const uint8_t *buf, uint32_t *resp_out);
	void     (*mask_sdio_irq)(void *ctx, bool enable);
	bool     (*recheck_sdio_irq)(void *ctx);
} sdio_hal_ops_t;

typedef void (*sdio_irq_cb_t)(void *ctx);

void sdio_hal_init(sdio_irq_cb_t irq_cb, void *irq_ctx);
bool sdio_hal_probe_dctrl2(void);
const sdio_hal_ops_t *sdio_hal_ops(void);

#ifdef __cplusplus
}
#endif

#endif /* SDIO_HAL_H_ */
