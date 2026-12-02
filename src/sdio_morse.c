/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Autonomous MM6108 SDIO bus layer.
 *
 * Implements SDIO enumeration (CMD0/CMD5/CMD3/CMD7/CMD52), cached Func1/Func2
 * 64 KiB address windows, CMD53 block+byte transfers (with DCTRL2 or power-of-2
 * fallback), MM6108 bus_double_read recovery, digital reset snooping, and
 * MM_WAKE / MM_BUSY deep sleep / warm wake control.
 *
 * Derived from MorseMicro/morse_driver (sdio.c, Copyright 2017-2023 Morse Micro,
 * GPL-2.0-or-later).
 */

#include "sdio_morse.h"

#include <stddef.h>
#include <string.h>

#include "dbg.h"

/* SDIO CCCR / FBR registers */
#define SDIO_CCCR_IOEx          0x02U
#define SDIO_CCCR_IORx          0x03U
#define SDIO_CCCR_IENx          0x04U
#define SDIO_CCCR_ABORT         0x06U
#define SDIO_CCCR_IF            0x07U
#define SDIO_CCCR_SPEED         0x13U

#define SDIO_CCCR_IF_4BIT       0x02U
#define SDIO_CCCR_IF_CD_DISABLE 0x80U
#define SDIO_CCCR_SPEED_SHS     0x01U
#define SDIO_CCCR_SPEED_EHS     0x02U

#define SDIO_FBR1_BLKSIZE_0     0x110U
#define SDIO_FBR1_BLKSIZE_1     0x111U
#define SDIO_FBR2_BLKSIZE_0     0x210U
#define SDIO_FBR2_BLKSIZE_1     0x211U

#define SDIO_R5_ERR_MASK        0xCB00U
#define SDIO_CMD5_READY_BIT     (1U << 31)
#define SDIO_OCR_3V3_WINDOW     0x00300000U

#define SDIO_INIT_CLOCK_HZ      400000U
#ifndef SDIO_DS_CLOCK_HZ
#define SDIO_DS_CLOCK_HZ        24000000U
#endif
#define SDIO_HS_CLOCK_HZ        48000000U

#ifndef SDIO_FORCE_1BIT
#define SDIO_FORCE_1BIT         0
#endif

#define BASE_SET_MAX_RETRIES    3

static uint32_t build_cmd52_arg(bool write, uint8_t fn, uint32_t addr, uint8_t val)
{
	return ((write ? 1U : 0U) << 31) |
	       (((uint32_t)fn & 0x7U) << 28) |
	       ((addr & 0x1FFFFU) << 9) |
	       (uint32_t)val;
}

static uint32_t build_cmd53_arg(bool write, uint8_t fn, bool block_mode,
				uint32_t addr, uint32_t count)
{
	return ((write ? 1U : 0U) << 31) |
	       (((uint32_t)fn & 0x7U) << 28) |
	       ((block_mode ? 1U : 0U) << 27) |
	       (1U << 26) | /* OP=1: incrementing address */
	       ((addr & 0x1FFFFU) << 9) |
	       (count & 0x1FFU);
}

static int cmd52_read(sdio_morse_t *sm, uint8_t fn, uint32_t addr, uint8_t *val_out)
{
	uint32_t resp = 0U;
	uint32_t arg = build_cmd52_arg(false, fn, addr, 0U);
	int err = sm->hal->send_cmd(sm->hal_ctx, 52U, arg, SDIO_RESP_SHORT_CRC, &resp);

	if (err != SDIO_OK) {
		return err;
	}
	if ((resp & SDIO_R5_ERR_MASK) != 0U) {
		return SDIO_ERR_DAT_OTHER;
	}
	if (val_out != NULL) {
		*val_out = (uint8_t)(resp & 0xFFU);
	}
	return SDIO_OK;
}

static int cmd52_write(sdio_morse_t *sm, uint8_t fn, uint32_t addr, uint8_t val)
{
	uint32_t resp = 0U;
	uint32_t arg = build_cmd52_arg(true, fn, addr, val);
	int err = sm->hal->send_cmd(sm->hal_ctx, 52U, arg, SDIO_RESP_SHORT_CRC, &resp);

	if (err != SDIO_OK) {
		return err;
	}
	if ((resp & SDIO_R5_ERR_MASK) != 0U) {
		return SDIO_ERR_DAT_OTHER;
	}
	return SDIO_OK;
}

static uint32_t calc_base_address(uint32_t addr, uint8_t access)
{
	return (addr & MORSE_SDIO_RW_ADDR_BOUNDARY_MASK) | ((uint32_t)access & 0x3U);
}

static int set_func_address_base(sdio_morse_t *sm, uint32_t addr, uint8_t access, bool bulk)
{
	uint32_t target = calc_base_address(addr, access);
	uint32_t *cur = bulk ? &sm->func2_base : &sm->func1_base;
	uint8_t fn = bulk ? 2U : 1U;
	bool unset = (*cur == MORSE_SDIO_BASE_ADDR_UNSET);

	if (!unset && *cur == target) {
		return SDIO_OK;
	}

	uint8_t b0 = (uint8_t)((addr >> 16) & 0xFFU);
	uint8_t b1 = (uint8_t)((addr >> 24) & 0xFFU);
	uint8_t b2 = access & 0x3U;

	for (int attempt = 0; attempt <= BASE_SET_MAX_RETRIES; attempt++) {
		int err = SDIO_OK;

		if (unset || b0 != (uint8_t)((*cur >> 16) & 0xFFU)) {
			err = cmd52_write(sm, fn, MORSE_REG_ADDRESS_WINDOW_0, b0);
			if (err != SDIO_OK) {
				goto retry_check;
			}
		}

		if (unset || b1 != (uint8_t)((*cur >> 24) & 0xFFU)) {
			err = cmd52_write(sm, fn, MORSE_REG_ADDRESS_WINDOW_1, b1);
			if (err != SDIO_OK) {
				goto retry_check;
			}
		}

		if (unset || b2 != (uint8_t)(*cur & 0x3U)) {
			err = cmd52_write(sm, fn, MORSE_REG_ADDRESS_CONFIG, b2);
			if (err != SDIO_OK) {
				goto retry_check;
			}
		}

		*cur = target;
		return SDIO_OK;

retry_check:
		if (err != SDIO_ERR_CMD_TIMEOUT || attempt == BASE_SET_MAX_RETRIES) {
			*cur = MORSE_SDIO_BASE_ADDR_UNSET;
			return err;
		}
	}

	*cur = MORSE_SDIO_BASE_ADDR_UNSET;
	return SDIO_ERR_CMD_TIMEOUT;
}

static int select_func(sdio_morse_t *sm, uint32_t addr, uint32_t size,
		       uint8_t access, uint8_t *fn_out)
{
	uint32_t target = calc_base_address(addr, access);

	/* Mirror morse_driver/sdio.c: use Func2 for >4B, or <=4B if Func2 matches. */
	if (size > 4U) {
		int err = set_func_address_base(sm, addr, access, true);
		if (err != SDIO_OK) {
			return err;
		}
		*fn_out = 2U;
		return SDIO_OK;
	}

	if (sm->func2_base != MORSE_SDIO_BASE_ADDR_UNSET && sm->func2_base == target) {
		*fn_out = 2U;
		return SDIO_OK;
	}

	int err = set_func_address_base(sm, addr, access, false);
	if (err != SDIO_OK) {
		return err;
	}
	*fn_out = 1U;
	return SDIO_OK;
}

static uint32_t largest_pow2_le(uint32_t n)
{
	uint32_t p = 1U;

	while ((p << 1) <= n && (p << 1) <= 256U) {
		p <<= 1;
	}
	return p;
}

static bool is_data_phase_err(int err)
{
	return err == SDIO_ERR_DAT_CRC ||
	       err == SDIO_ERR_DAT_TIMEOUT ||
	       err == SDIO_ERR_DAT_OTHER;
}

static void sdio_abort_io(sdio_morse_t *sm, uint8_t fn)
{
	(void)cmd52_write(sm, 0U, SDIO_CCCR_ABORT, (uint8_t)(fn & 0x07U));
}

static int cmd53_read_chunk(sdio_morse_t *sm, uint8_t fn, uint32_t offset,
			    uint8_t *dst, uint32_t len)
{
	uint32_t done = 0U;

	while (done < len) {
		uint32_t rem = len - done;
		uint32_t resp = 0U;

		if (rem >= SDIO_BLOCK_SIZE) {
			uint32_t blocks = rem / SDIO_BLOCK_SIZE;
			if (blocks > 511U) {
				blocks = 511U;
			}
			uint32_t xfer = blocks * SDIO_BLOCK_SIZE;
			uint32_t arg = build_cmd53_arg(false, fn, true, offset + done, blocks);
			int err = sm->hal->cmd53_read(sm->hal_ctx, arg, SDIO_BLOCK_SIZE,
						      true, xfer, dst + done, &resp);
			if (err != SDIO_OK) {
				if (is_data_phase_err(err)) {
					sdio_abort_io(sm, fn);
				}
				return err;
			}
			done += xfer;
		} else if (sm->hal->has_dctrl2(sm->hal_ctx)) {
			uint32_t arg = build_cmd53_arg(false, fn, false, offset + done, rem);
			int err = sm->hal->cmd53_read(sm->hal_ctx, arg, (uint16_t)rem,
						      false, rem, dst + done, &resp);
			if (err != SDIO_OK) {
				if (is_data_phase_err(err)) {
					sdio_abort_io(sm, fn);
				}
				return err;
			}
			done += rem;
		} else {
			uint32_t step = largest_pow2_le(rem);
			uint32_t arg = build_cmd53_arg(false, fn, false, offset + done, step);
			int err = sm->hal->cmd53_read(sm->hal_ctx, arg, (uint16_t)step,
						      false, step, dst + done, &resp);
			if (err != SDIO_OK) {
				if (is_data_phase_err(err)) {
					sdio_abort_io(sm, fn);
				}
				return err;
			}
			done += step;
		}
	}

	/*
	 * MM6108 bus_double_read erratum workaround (from morse_driver/sdio.c):
	 * SDIO read occasionally duplicates the first 4-byte word into bytes 4..7.
	 */
	if (len >= 8U && memcmp(dst, dst + 4, 4) == 0) {
		uint32_t resp = 0U;
		uint32_t arg = build_cmd53_arg(false, fn, false, offset, 8U);
		int err = sm->hal->cmd53_read(sm->hal_ctx, arg, 8U, false, 8U, dst, &resp);
		if (err != SDIO_OK) {
			if (is_data_phase_err(err)) {
				sdio_abort_io(sm, fn);
			}
			return err;
		}
	}

	return SDIO_OK;
}

static int cmd53_write_chunk(sdio_morse_t *sm, uint8_t fn, uint32_t offset,
			     const uint8_t *src, uint32_t len)
{
	uint32_t done = 0U;

	while (done < len) {
		uint32_t rem = len - done;
		uint32_t resp = 0U;

		if (rem >= SDIO_BLOCK_SIZE) {
			uint32_t blocks = rem / SDIO_BLOCK_SIZE;
			if (blocks > 511U) {
				blocks = 511U;
			}
			uint32_t xfer = blocks * SDIO_BLOCK_SIZE;
			uint32_t arg = build_cmd53_arg(true, fn, true, offset + done, blocks);
			int err = sm->hal->cmd53_write(sm->hal_ctx, arg, SDIO_BLOCK_SIZE,
						       true, xfer, src + done, &resp);
			if (err != SDIO_OK) {
				if (is_data_phase_err(err)) {
					sdio_abort_io(sm, fn);
				}
				return err;
			}
			done += xfer;
		} else if (sm->hal->has_dctrl2(sm->hal_ctx)) {
			uint32_t arg = build_cmd53_arg(true, fn, false, offset + done, rem);
			int err = sm->hal->cmd53_write(sm->hal_ctx, arg, (uint16_t)rem,
						       false, rem, src + done, &resp);
			if (err != SDIO_OK) {
				if (is_data_phase_err(err)) {
					sdio_abort_io(sm, fn);
				}
				return err;
			}
			done += rem;
		} else {
			uint32_t step = largest_pow2_le(rem);
			uint32_t arg = build_cmd53_arg(true, fn, false, offset + done, step);
			int err = sm->hal->cmd53_write(sm->hal_ctx, arg, (uint16_t)step,
						       false, step, src + done, &resp);
			if (err != SDIO_OK) {
				if (is_data_phase_err(err)) {
					sdio_abort_io(sm, fn);
				}
				return err;
			}
			done += step;
		}
	}

	return SDIO_OK;
}

void sdio_morse_init(sdio_morse_t *sm, const sdio_hal_ops_t *hal, void *hal_ctx, bool enable_hs)
{
	memset(sm, 0, sizeof(*sm));
	sm->hal = hal;
	sm->hal_ctx = hal_ctx;
	sm->enable_hs = enable_hs;
	sdio_morse_reset_base_addr(sm);
}

void sdio_morse_reset_base_addr(sdio_morse_t *sm)
{
	sm->func1_base = MORSE_SDIO_BASE_ADDR_UNSET;
	sm->func2_base = MORSE_SDIO_BASE_ADDR_UNSET;
}

void sdio_morse_hard_reset(sdio_morse_t *sm)
{
	sm->hard_reset_count++;
	sm->hal->set_power(sm->hal_ctx, false);
	sm->powered = false;
	sm->card_ready = false;
	sm->chip_asleep = false;
	sm->high_speed_active = false;
	sm->rca = 0U;
	sdio_morse_reset_base_addr(sm);

	sm->hal->set_wake(sm->hal_ctx, true);
	sm->hal->set_reset(sm->hal_ctx, true);
	sm->hal->delay_ms(sm->hal_ctx, 10U);
	sm->hal->set_reset(sm->hal_ctx, false);
	sm->hal->delay_ms(sm->hal_ctx, 20U);
}

bool sdio_morse_probe_alive(sdio_morse_t *sm)
{
	uint8_t val = 0U;

	if (!sm->card_ready) {
		return false;
	}

	sdio_morse_wake(sm);
	int err = cmd52_read(sm, 0U, SDIO_CCCR_IORx, &val);
	return (err == SDIO_OK) && ((val & 0x06U) == 0x06U);
}

int sdio_morse_card_init(sdio_morse_t *sm)
{
	uint32_t resp = 0U;
	uint8_t val = 0U;
	const char *stage = "start";
	int err;

	sdio_morse_hard_reset(sm);

	sm->hal->set_bus_width(sm->hal_ctx, false, false);
	sm->hal->set_clock(sm->hal_ctx, SDIO_INIT_CLOCK_HZ);
	sm->hal->set_power(sm->hal_ctx, true);
	sm->powered = true;
	sm->hal->delay_ms(sm->hal_ctx, 5U);

	/* CMD0: reset SDIO state */
	stage = "CMD0";
	err = sm->hal->send_cmd(sm->hal_ctx, 0U, 0U, SDIO_RESP_NONE, &resp);
	if (err != SDIO_OK) {
		goto fail;
	}

	/* CMD5 probe (arg = 0) */
	stage = "CMD5 probe";
	err = sm->hal->send_cmd(sm->hal_ctx, 5U, 0U, SDIO_RESP_SHORT_NOCRC, &resp);
	if (err != SDIO_OK) {
		goto fail;
	}

	uint32_t ocr = resp & SDIO_OCR_3V3_WINDOW;
	if (ocr == 0U) {
		ocr = SDIO_OCR_3V3_WINDOW;
	}

	/* CMD5 voltage negotiation loop until Card Ready (bit 31) */
	stage = "CMD5 ocr";
	bool ready = false;
	for (int i = 0; i < 100; i++) {
		err = sm->hal->send_cmd(sm->hal_ctx, 5U, ocr, SDIO_RESP_SHORT_NOCRC, &resp);
		if (err != SDIO_OK) {
			goto fail;
		}
		if ((resp & SDIO_CMD5_READY_BIT) != 0U) {
			ready = true;
			break;
		}
		sm->hal->delay_ms(sm->hal_ctx, 5U);
	}
	if (!ready) {
		stage = "CMD5 ready";
		err = SDIO_ERR_CARD_INIT;
		goto fail;
	}

	/* CMD3: get relative card address */
	stage = "CMD3";
	err = sm->hal->send_cmd(sm->hal_ctx, 3U, 0U, SDIO_RESP_SHORT_CRC, &resp);
	if (err != SDIO_OK) {
		goto fail;
	}
	sm->rca = resp & 0xFFFF0000U;

	/* CMD7: select card */
	stage = "CMD7";
	err = sm->hal->send_cmd(sm->hal_ctx, 7U, sm->rca, SDIO_RESP_SHORT_CRC, &resp);
	if (err != SDIO_OK) {
		goto fail;
	}

	/* Enable 4-bit (or 1-bit if SDIO_FORCE_1BIT) bus width in CCCR */
	bool four_bit = (SDIO_FORCE_1BIT == 0);
	stage = "CCCR_IF rd";
	err = cmd52_read(sm, 0U, SDIO_CCCR_IF, &val);
	if (err != SDIO_OK) {
		goto fail;
	}
	val = (uint8_t)((val & ~0x03U) |
			(four_bit ? SDIO_CCCR_IF_4BIT : 0U) |
			SDIO_CCCR_IF_CD_DISABLE);
	stage = "CCCR_IF wr";
	err = cmd52_write(sm, 0U, SDIO_CCCR_IF, val);
	if (err != SDIO_OK) {
		goto fail;
	}

	/* Negotiate SDIO High-Speed if requested and supported */
	bool use_hs = false;
	if (sm->enable_hs) {
		stage = "CCCR_SPEED rd";
		err = cmd52_read(sm, 0U, SDIO_CCCR_SPEED, &val);
		if (err != SDIO_OK) {
			goto fail;
		}
		if ((val & SDIO_CCCR_SPEED_SHS) != 0U) {
			stage = "CCCR_SPEED wr";
			err = cmd52_write(sm, 0U, SDIO_CCCR_SPEED, SDIO_CCCR_SPEED_EHS);
			if (err != SDIO_OK) {
				goto fail;
			}
			use_hs = true;
		}
	}

	sm->high_speed_active = use_hs;
	sm->hal->set_bus_width(sm->hal_ctx, four_bit, use_hs);
	sm->hal->set_clock(sm->hal_ctx, use_hs ? SDIO_HS_CLOCK_HZ : SDIO_DS_CLOCK_HZ);

	/* Enable Func1 & Func2 */
	stage = "IOEx";
	err = cmd52_write(sm, 0U, SDIO_CCCR_IOEx, 0x06U);
	if (err != SDIO_OK) {
		goto fail;
	}

	stage = "IORx";
	bool io_ready = false;
	for (int i = 0; i < 100; i++) {
		err = cmd52_read(sm, 0U, SDIO_CCCR_IORx, &val);
		if (err != SDIO_OK) {
			goto fail;
		}
		if ((val & 0x06U) == 0x06U) {
			io_ready = true;
			break;
		}
		sm->hal->delay_ms(sm->hal_ctx, 5U);
	}
	if (!io_ready) {
		stage = "IORx ready";
		err = SDIO_ERR_CARD_INIT;
		goto fail;
	}

	/* Configure 512-byte block size on FBR1 and FBR2 */
	stage = "FBR1_BLK0";
	err = cmd52_write(sm, 0U, SDIO_FBR1_BLKSIZE_0, (uint8_t)(SDIO_BLOCK_SIZE & 0xFFU));
	if (err != SDIO_OK) {
		goto fail;
	}
	stage = "FBR1_BLK1";
	err = cmd52_write(sm, 0U, SDIO_FBR1_BLKSIZE_1, (uint8_t)(SDIO_BLOCK_SIZE >> 8));
	if (err != SDIO_OK) {
		goto fail;
	}
	stage = "FBR2_BLK0";
	err = cmd52_write(sm, 0U, SDIO_FBR2_BLKSIZE_0, (uint8_t)(SDIO_BLOCK_SIZE & 0xFFU));
	if (err != SDIO_OK) {
		goto fail;
	}
	stage = "FBR2_BLK1";
	err = cmd52_write(sm, 0U, SDIO_FBR2_BLKSIZE_1, (uint8_t)(SDIO_BLOCK_SIZE >> 8));
	if (err != SDIO_OK) {
		goto fail;
	}

	/* Enable Func1 interrupt + Master interrupt enable (IENM | IEN1 = 0x03) */
	stage = "IENx";
	err = cmd52_write(sm, 0U, SDIO_CCCR_IENx, 0x03U);
	if (err != SDIO_OK) {
		goto fail;
	}

	sdio_morse_reset_base_addr(sm);
	sm->card_ready = true;
	sm->chip_asleep = false;
	sm->hal->mask_sdio_irq(sm->hal_ctx, true);
	dbg_printf("sdio_init: OK rca=%04x hs=%u\n",
		   (unsigned int)(sm->rca >> 16), (unsigned int)(sm->high_speed_active ? 1U : 0U));
	return SDIO_OK;

fail:
	(void)stage;
	dbg_printf("sdio_init: FAIL at %s (err=%d resp=%08x)\n", stage, err, (unsigned int)resp);
	sm->card_ready = false;
	return err;
}

int sdio_morse_read(sdio_morse_t *sm, uint32_t addr, uint8_t *data, uint32_t len)
{
	if (!sm->card_ready || data == NULL) {
		return SDIO_ERR_INVALID_ARG;
	}

	uint32_t offset = 0U;
	uint32_t remaining = len;

	while (remaining > 0U) {
		uint32_t cur_addr = addr + offset;
		uint32_t window_end = cur_addr | ~MORSE_SDIO_RW_ADDR_BOUNDARY_MASK;
		uint32_t max_in_win = (window_end - cur_addr) + 1U;
		uint32_t chunk = (remaining < max_in_win) ? remaining : max_in_win;

		uint8_t access = (((chunk & 3U) == 0U) && ((cur_addr & 3U) == 0U))
					 ? MORSE_CONFIG_ACCESS_4BYTE
					 : MORSE_CONFIG_ACCESS_1BYTE;

		uint8_t fn = 1U;
		int err = select_func(sm, cur_addr, chunk, access, &fn);
		if (err != SDIO_OK) {
			return err;
		}

		uint32_t reg_off = cur_addr & 0xFFFFU;
		if (access == MORSE_CONFIG_ACCESS_4BYTE) {
			err = cmd53_read_chunk(sm, fn, reg_off, data + offset, chunk);
			if (err != SDIO_OK) {
				return err;
			}
		} else {
			for (uint32_t i = 0U; i < chunk; i++) {
				err = cmd52_read(sm, fn, reg_off + i, data + offset + i);
				if (err != SDIO_OK) {
					return err;
				}
			}
		}

		offset += chunk;
		remaining -= chunk;
	}

	return SDIO_OK;
}

int sdio_morse_write(sdio_morse_t *sm, uint32_t addr, const uint8_t *data, uint32_t len)
{
	if (data == NULL) {
		return SDIO_ERR_INVALID_ARG;
	}

	bool is_digital_reset = false;
	if (addr == MM6108_REG_RESET && len == 4U) {
		uint32_t val = (uint32_t)data[0] |
			       ((uint32_t)data[1] << 8) |
			       ((uint32_t)data[2] << 16) |
			       ((uint32_t)data[3] << 24);
		is_digital_reset = (val == MM6108_REG_RESET_VALUE);
	}

	if (!sm->card_ready) {
		if (is_digital_reset) {
			dbg_printf("sdio: 0xDEAD write while card not ready, hard-resetting card\n");
			return sdio_morse_card_init(sm);
		}
		return SDIO_ERR_INVALID_ARG;
	}

	uint32_t offset = 0U;
	uint32_t remaining = len;

	while (remaining > 0U) {
		uint32_t cur_addr = addr + offset;
		uint32_t window_end = cur_addr | ~MORSE_SDIO_RW_ADDR_BOUNDARY_MASK;
		uint32_t max_in_win = (window_end - cur_addr) + 1U;
		uint32_t chunk = (remaining < max_in_win) ? remaining : max_in_win;

		uint8_t access = (((chunk & 3U) == 0U) && ((cur_addr & 3U) == 0U))
					 ? MORSE_CONFIG_ACCESS_4BYTE
					 : MORSE_CONFIG_ACCESS_1BYTE;

		uint8_t fn = 1U;
		int err = select_func(sm, cur_addr, chunk, access, &fn);
		if (err != SDIO_OK) {
			if (is_digital_reset) {
				dbg_printf("sdio: 0xDEAD write failed (%d), hard-resetting card\n", err);
				return sdio_morse_card_init(sm);
			}
			return err;
		}

		uint32_t reg_off = cur_addr & 0xFFFFU;
		if (access == MORSE_CONFIG_ACCESS_4BYTE) {
			err = cmd53_write_chunk(sm, fn, reg_off, data + offset, chunk);
			if (err != SDIO_OK) {
				if (is_digital_reset) {
					dbg_printf("sdio: 0xDEAD write failed (%d), hard-resetting card\n", err);
					return sdio_morse_card_init(sm);
				}
				return err;
			}
		} else {
			for (uint32_t i = 0U; i < chunk; i++) {
				err = cmd52_write(sm, fn, reg_off + i, data[offset + i]);
				if (err != SDIO_OK) {
					return err;
				}
			}
		}

		offset += chunk;
		remaining -= chunk;
	}

	/* Snoop MM6108 digital reset so cached SDIO address windows are invalidated. */
	if (is_digital_reset) {
		sdio_morse_reset_base_addr(sm);
	}

	return SDIO_OK;
}

void sdio_morse_sleep(sdio_morse_t *sm)
{
	if (!sm->card_ready || sm->chip_asleep) {
		return;
	}

	sm->hal->mask_sdio_irq(sm->hal_ctx, false);
	sm->hal->set_clock_en(sm->hal_ctx, false);
	sdio_morse_reset_base_addr(sm);
	sm->hal->set_wake(sm->hal_ctx, false);
	sm->chip_asleep = true;
}

void sdio_morse_wake(sdio_morse_t *sm)
{
	if (!sm->card_ready || !sm->chip_asleep) {
		return;
	}

	sm->hal->set_wake(sm->hal_ctx, true);

	uint32_t start = sm->hal->millis(sm->hal_ctx);
	while (!sm->hal->get_busy(sm->hal_ctx)) {
		if ((uint32_t)(sm->hal->millis(sm->hal_ctx) - start) >= MM6108_WARM_BOOT_TIME_MS) {
			break;
		}
		sm->hal->delay_ms(sm->hal_ctx, 1U);
	}

	sm->hal->set_clock_en(sm->hal_ctx, true);
	sm->hal->mask_sdio_irq(sm->hal_ctx, true);
	sm->chip_asleep = false;
}
