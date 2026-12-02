/*
 * CH32V305 SDIO host + DMA2 Channel 4 driver for Morse MM6108 bridge.
 */

#include "sdio_hal.h"

#include "board.h"
#include "ch32v30x.h"
#include "dbg.h"
#include "sdio_hal_math.h"

_Static_assert(SDIO_HAL_DCTRL_DBLOCKSIZE_SHIFT == (uint32_t)SDIO_DCTRL_DBLOCKSIZE_SHIFT,
	       "DCTRL DBLOCKSIZE shift mismatch");
_Static_assert(SDIO_HAL_DCTRL2_RANDOM_LEN_EN == SDIO_DCTRL2_RANDOM_LEN_EN,
	       "DCTRL2 RANDOM_LEN_EN mismatch");
_Static_assert(SDIO_HAL_DCTRL2_DBLOCKSIZE2_MASK == SDIO_DCTRL2_DBLOCKSIZE2_MASK,
	       "DCTRL2 DBLOCKSIZE2_MASK mismatch");

#define SDIO_CMD_POLL_TIMEOUT   1000000U
#define SDIO_DATA_POLL_TIMEOUT 20000000U
#define SDIO_DTIMER_CYCLES     0x02000000U

static sdio_irq_cb_t g_irq_cb;
static void *g_irq_ctx;
static bool g_has_dctrl2;
static bool g_powered;
static bool g_four_bit;
static uint32_t g_clkdiv = 178U; /* 72 MHz / (178 + 2) = 400 kHz */

static inline void sdio_clkcr_delay(void)
{
	/* RM §28.6.2: wait >= 7 HCLK cycles around CLKCR updates */
	for (int i = 0; i < 16; i++) {
		__asm volatile("nop");
	}
}

static void apply_clkcr(bool clken)
{
	uint32_t clkcr = (g_clkdiv & SDIO_CLKCR_CLKDIV_MASK) |
			 (g_four_bit ? SDIO_CLKCR_WIDBUS_4B : SDIO_CLKCR_WIDBUS_1B) |
			 (clken ? SDIO_CLKCR_CLKEN : 0U);

	sdio_clkcr_delay();
	SDIO->CLKCR = clkcr;
	sdio_clkcr_delay();
}

static void dma2_ch4_stop(void)
{
	DMA2_Channel4->CFGR = 0U;
	DMA2->INTFCR = DMA2_FLAG_GIF4 | DMA2_FLAG_TCIF4 | DMA2_FLAG_HTIF4 | DMA2_FLAG_TEIF4;
}

static void sdio_recover_cpsm(bool hard_bounce)
{
	SDIO->CMD = 0U;
	for (uint32_t i = 0U; i < 10000U && (SDIO->STA & SDIO_STA_CMDACT) != 0U; i++) {
	}
	board_delay_us(10U);
	SDIO->ICR = SDIO_CMD_FLAGS_MASK;

	if (hard_bounce && g_powered) {
		uint32_t saved_mask = SDIO->MASK;

		SDIO->MASK = 0U;
		SDIO->CMD = 0U;
		SDIO->DCTRL = 0U;
		SDIO_DCTRL2 = 0U;
		sdio_clkcr_delay();
		apply_clkcr(false);
		SDIO->POWER = SDIO_POWER_OFF;
		board_delay_us(10U);
		SDIO->POWER = SDIO_POWER_ON;
		apply_clkcr(true);
		SDIO->DCTRL = SDIO_DCTRL_SDIOEN;
		SDIO->ICR = SDIO_CMD_FLAGS_MASK | SDIO_DATA_FLAGS_MASK | SDIO_STA_SDIOIT;
		SDIO->MASK = saved_mask;
	}
}

__attribute__((interrupt, used)) void SDIO_IRQHandler(void)
{
	if ((SDIO->STA & SDIO_STA_SDIOIT) != 0U) {
		/* Mask SDIOITIE until host bus activity clears the level IRQ */
		SDIO->MASK &= ~SDIO_STA_SDIOIT;
		SDIO->ICR = SDIO_STA_SDIOIT;
		if (g_irq_cb != NULL) {
			g_irq_cb(g_irq_ctx);
		}
	}
}

void sdio_hal_init(sdio_irq_cb_t irq_cb, void *irq_ctx)
{
	g_irq_cb = irq_cb;
	g_irq_ctx = irq_ctx;
	g_powered = false;
	g_four_bit = false;
	g_clkdiv = 178U;
	board_set_hclk_div2(true);

	/* PC8..PC11: D0..D3, PC12: CLK, PD2: CMD (board has pull-ups on CMD/D0..3) */
	gpio_config_pin(GPIOC, 8U, GPIO_MODE_AF_PP_50M);
	gpio_config_pin(GPIOC, 9U, GPIO_MODE_AF_PP_50M);
	gpio_config_pin(GPIOC, 10U, GPIO_MODE_AF_PP_50M);
	gpio_config_pin(GPIOC, 11U, GPIO_MODE_AF_PP_50M);
	gpio_config_pin(GPIOC, 12U, GPIO_MODE_AF_PP_50M);
	gpio_config_pin(GPIOD, 2U, GPIO_MODE_AF_PP_50M);

	dma2_ch4_stop();
	SDIO->POWER = SDIO_POWER_OFF;
	SDIO->CLKCR = 0U;
	SDIO->CMD = 0U;
	SDIO->DCTRL = 0U;
	SDIO->MASK = 0U;
	SDIO->ICR = 0xFFFFFFFFU;

	/* Probe WCH DCTRL2 RANDOM_LEN_EN support on this silicon lot */
	SDIO_DCTRL2 = SDIO_DCTRL2_RANDOM_LEN_EN | 12U;
	g_has_dctrl2 = ((SDIO_DCTRL2 & (SDIO_DCTRL2_RANDOM_LEN_EN | SDIO_DCTRL2_DBLOCKSIZE2_MASK)) ==
			(SDIO_DCTRL2_RANDOM_LEN_EN | 12U));
	SDIO_DCTRL2 = 0U;

	NVIC_EnableIRQ(SDIO_IRQn);
}

bool sdio_hal_probe_dctrl2(void)
{
	return g_has_dctrl2;
}

static bool hal_has_dctrl2(void *ctx)
{
	(void)ctx;
	return g_has_dctrl2;
}

static void hal_set_reset(void *ctx, bool asserted)
{
	(void)ctx;
	board_set_card_reset(asserted);
}

static void hal_set_wake(void *ctx, bool high)
{
	(void)ctx;
	board_set_mm_wake(high);
}

static bool hal_get_busy(void *ctx)
{
	(void)ctx;
	return board_get_mm_busy();
}

static void hal_set_power(void *ctx, bool on)
{
	(void)ctx;
	g_powered = on;

	if (on) {
		dbg_printf("sdio: pwr_on pins RST=%u WAKE=%u BUSY=%u CMD=%u D3..0=%x\n",
			   (unsigned int)((GPIOB->INDR >> BOARD_RESET_PIN) & 1U),
			   (unsigned int)((GPIOB->INDR >> BOARD_WAKE_PIN) & 1U),
			   (unsigned int)(board_get_mm_busy() ? 1U : 0U),
			   (unsigned int)((GPIOD->INDR >> 2U) & 1U),
			   (unsigned int)((GPIOC->INDR >> 8U) & 0xFU));
		SDIO->POWER = SDIO_POWER_ON;
		apply_clkcr(true);
		SDIO->DCTRL = SDIO_DCTRL_SDIOEN;
		SDIO->ICR = SDIO_CMD_FLAGS_MASK | SDIO_DATA_FLAGS_MASK | SDIO_STA_SDIOIT;
		SDIO->MASK = 0U;
	} else {
		SDIO->MASK = 0U;
		dma2_ch4_stop();
		SDIO->CMD = 0U;
		SDIO->DCTRL = 0U;
		SDIO_DCTRL2 = 0U;
		sdio_clkcr_delay();
		apply_clkcr(false);
		SDIO->POWER = SDIO_POWER_OFF;
		SDIO->ICR = SDIO_CMD_FLAGS_MASK | SDIO_DATA_FLAGS_MASK | SDIO_STA_SDIOIT;
	}
}

static void hal_set_clock_en(void *ctx, bool enable)
{
	(void)ctx;
	apply_clkcr(enable && g_powered);
}

static void hal_set_bus_width(void *ctx, bool four_bit, bool high_speed)
{
	(void)ctx;
	(void)high_speed;
	g_four_bit = four_bit;
	apply_clkcr(g_powered);
}

static void hal_set_clock(void *ctx, uint32_t hz)
{
	(void)ctx;
	bool div2 = false;
	uint32_t div = 1U;

	/* Temporarily halve HCLK to 72 MHz for <= 560 kHz so CLKDIV reaches 400 kHz */
	sdio_calc_clock(hz, &div2, &div, NULL);
	board_set_hclk_div2(div2);
	g_clkdiv = div;
	apply_clkcr(g_powered);
}

static void hal_delay_ms(void *ctx, uint32_t ms)
{
	(void)ctx;
	board_delay_ms(ms);
}

static uint32_t hal_millis(void *ctx)
{
	(void)ctx;
	return board_millis();
}

static int hal_send_cmd(void *ctx, uint8_t cmd_idx, uint32_t arg,
			sdio_resp_type_t resp_type, uint32_t *resp_out)
{
	(void)ctx;
	if (resp_out != NULL) {
		*resp_out = 0U;
	}

	SDIO->ICR = SDIO_CMD_FLAGS_MASK;
	SDIO->ARG = arg;

	uint32_t cmd = ((uint32_t)cmd_idx & SDIO_CMD_INDEX_MASK) | SDIO_CMD_CPSMEN;
	if (resp_type != SDIO_RESP_NONE) {
		cmd |= SDIO_CMD_WAITRESP_SHORT;
	}
	SDIO->CMD = cmd;

	uint32_t wait_mask = (resp_type == SDIO_RESP_NONE)
				 ? SDIO_STA_CMDSENT
				 : (SDIO_STA_CMDREND | SDIO_STA_CCRCFAIL | SDIO_STA_CTIMEOUT);

	uint32_t sta = 0U;
	uint32_t timeout = SDIO_CMD_POLL_TIMEOUT;
	while (timeout-- > 0U) {
		sta = SDIO->STA;
		if ((sta & wait_mask) != 0U) {
			break;
		}
	}

	SDIO->ICR = SDIO_CMD_FLAGS_MASK;

	if ((sta & wait_mask) == 0U) {
		dbg_printf("sdio: CMD%u arg=%08x err=%d STA=%08x RESP1=%08x\n",
			   (unsigned int)cmd_idx, (unsigned int)arg,
			   SDIO_ERR_CMD_TIMEOUT, (unsigned int)sta, (unsigned int)SDIO->RESP1);
		sdio_recover_cpsm(true);
		return SDIO_ERR_CMD_TIMEOUT;
	}
	if ((sta & SDIO_STA_CTIMEOUT) != 0U) {
		dbg_printf("sdio: CMD%u arg=%08x err=%d STA=%08x RESP1=%08x\n",
			   (unsigned int)cmd_idx, (unsigned int)arg,
			   SDIO_ERR_CMD_TIMEOUT, (unsigned int)sta, (unsigned int)SDIO->RESP1);
		sdio_recover_cpsm(false);
		return SDIO_ERR_CMD_TIMEOUT;
	}
	if ((sta & SDIO_STA_CCRCFAIL) != 0U && resp_type == SDIO_RESP_SHORT_CRC) {
		dbg_printf("sdio: CMD%u arg=%08x err=%d STA=%08x RESP1=%08x\n",
			   (unsigned int)cmd_idx, (unsigned int)arg,
			   SDIO_ERR_CMD_CRC, (unsigned int)sta, (unsigned int)SDIO->RESP1);
		sdio_recover_cpsm(false);
		return SDIO_ERR_CMD_CRC;
	}

	if (resp_type != SDIO_RESP_NONE && resp_out != NULL) {
		*resp_out = SDIO->RESP1;
	}
	return SDIO_OK;
}

static uint32_t encode_dctrl_blksz(uint16_t blksz)
{
	uint32_t dctrl_blksz = 0U;
	uint32_t dctrl2 = 0U;

	sdio_encode_blksz_regs(blksz, &dctrl_blksz, &dctrl2);
	SDIO_DCTRL2 = dctrl2;
	return dctrl_blksz;
}

static void dma2_ch4_start(void *buf, uint32_t word_count, bool mem_to_periph)
{
	DMA2_Channel4->CFGR = 0U;
	DMA2->INTFCR = DMA2_FLAG_GIF4 | DMA2_FLAG_TCIF4 | DMA2_FLAG_HTIF4 | DMA2_FLAG_TEIF4;
	DMA2_Channel4->PADDR = (uint32_t)(uintptr_t)&SDIO->FIFO;
	DMA2_Channel4->MADDR = (uint32_t)(uintptr_t)buf;
	DMA2_Channel4->CNTR = word_count;
	DMA2_Channel4->CFGR = DMA_CFGR_PL_HIGH |
			      DMA_CFGR_MSIZE32 |
			      DMA_CFGR_PSIZE32 |
			      DMA_CFGR_MINC |
			      (mem_to_periph ? DMA_CFGR_DIR_M2P : 0U) |
			      DMA_CFGR_EN;
}

static int map_data_error(uint32_t sta)
{
	if ((sta & SDIO_STA_DCRCFAIL) != 0U) {
		return SDIO_ERR_DAT_CRC;
	}
	if ((sta & SDIO_STA_DTIMEOUT) != 0U) {
		return SDIO_ERR_DAT_TIMEOUT;
	}
	return SDIO_ERR_DAT_OTHER;
}

static int hal_cmd53_read(void *ctx, uint32_t arg, uint16_t blksz,
			  bool block_mode, uint32_t total_len,
			  uint8_t *buf, uint32_t *resp_out)
{
	(void)ctx;
	(void)block_mode;

	bool use_dma = sdio_should_use_dma((uintptr_t)buf, total_len);

	SDIO->ICR = SDIO_DATA_FLAGS_MASK;
	SDIO->DTIMER = SDIO_DTIMER_CYCLES;
	SDIO->DLEN = total_len;

	uint32_t dctrl = encode_dctrl_blksz(blksz) |
			 SDIO_DCTRL_SDIOEN |
			 SDIO_DCTRL_DTDIR |
			 SDIO_DCTRL_DTEN |
			 (use_dma ? SDIO_DCTRL_DMAEN : 0U);

	if (use_dma) {
		dma2_ch4_start(buf, total_len >> 2, false);
	}

	/* Arm DPSM before sending CMD53 so Wait_R catches the card's start bit */
	SDIO->DCTRL = dctrl;

	int cmd_err = hal_send_cmd(NULL, 53U, arg, SDIO_RESP_SHORT_CRC, resp_out);
	if (cmd_err != SDIO_OK) {
		dma2_ch4_stop();
		SDIO->DCTRL = SDIO_DCTRL_SDIOEN;
		SDIO_DCTRL2 = 0U;
		sdio_clkcr_delay();
		SDIO->ICR = SDIO_DATA_FLAGS_MASK;
		return cmd_err;
	}

	const uint32_t err_mask = SDIO_STA_DCRCFAIL | SDIO_STA_DTIMEOUT |
				  SDIO_STA_RXOVERR | SDIO_STA_STBITERR;
	uint32_t sta = 0U;
	uint32_t timeout = SDIO_DATA_POLL_TIMEOUT;

	bool dma_ok = true;
	if (use_dma) {
		while (timeout-- > 0U) {
			sta = SDIO->STA;
			if ((sta & (err_mask | SDIO_STA_DATAEND)) != 0U) {
				break;
			}
		}
		if ((sta & SDIO_STA_DATAEND) != 0U && (sta & err_mask) == 0U) {
			uint32_t dma_to = SDIO_CMD_POLL_TIMEOUT;
			while ((DMA2->INTFR & (DMA2_FLAG_TCIF4 | DMA2_FLAG_TEIF4)) == 0U &&
			       dma_to-- > 0U) {
			}
			if ((DMA2->INTFR & DMA2_FLAG_TCIF4) == 0U ||
			    (DMA2->INTFR & DMA2_FLAG_TEIF4) != 0U) {
				dma_ok = false;
			}
		}
	} else {
		uint32_t offset = 0U;
		while (timeout-- > 0U) {
			sta = SDIO->STA;
			while ((SDIO->STA & SDIO_STA_RXDAVL) != 0U) {
				uint32_t word = SDIO->FIFO;
				for (uint32_t b = 0U; b < 4U && offset < total_len; b++) {
					buf[offset++] = (uint8_t)((word >> (b * 8U)) & 0xFFU);
				}
			}
			if ((sta & (err_mask | SDIO_STA_DATAEND)) != 0U) {
				break;
			}
		}
		while ((SDIO->STA & SDIO_STA_RXDAVL) != 0U) {
			uint32_t word = SDIO->FIFO;
			for (uint32_t b = 0U; b < 4U && offset < total_len; b++) {
				buf[offset++] = (uint8_t)((word >> (b * 8U)) & 0xFFU);
			}
		}
	}

	uint32_t dcount = SDIO->DCOUNT;

	dma2_ch4_stop();
	SDIO->DCTRL = SDIO_DCTRL_SDIOEN;
	SDIO_DCTRL2 = 0U;
	sdio_clkcr_delay();
	SDIO->ICR = SDIO_DATA_FLAGS_MASK;

	if ((sta & err_mask) != 0U) {
		int err = map_data_error(sta);
		dbg_printf("sdio: CMD53 rd arg=%08x len=%u err=%d STA=%08x DCOUNT=%u data=%02x %02x %02x %02x\n",
			   (unsigned int)arg, (unsigned int)total_len, err,
			   (unsigned int)sta, (unsigned int)dcount,
			   (unsigned int)(total_len > 0U ? buf[0] : 0U),
			   (unsigned int)(total_len > 1U ? buf[1] : 0U),
			   (unsigned int)(total_len > 2U ? buf[2] : 0U),
			   (unsigned int)(total_len > 3U ? buf[3] : 0U));
		return err;
	}
	if ((sta & SDIO_STA_DATAEND) == 0U) {
		dbg_printf("sdio: CMD53 rd arg=%08x len=%u err=%d STA=%08x DCOUNT=%u\n",
			   (unsigned int)arg, (unsigned int)total_len, SDIO_ERR_DAT_TIMEOUT,
			   (unsigned int)sta, (unsigned int)dcount);
		return SDIO_ERR_DAT_TIMEOUT;
	}
	if (!dma_ok) {
		dbg_printf("sdio: CMD53 rd arg=%08x len=%u err=%d STA=%08x DCOUNT=%u\n",
			   (unsigned int)arg, (unsigned int)total_len, SDIO_ERR_DAT_OTHER,
			   (unsigned int)sta, (unsigned int)dcount);
		return SDIO_ERR_DAT_OTHER;
	}
	return SDIO_OK;
}

static int hal_cmd53_write(void *ctx, uint32_t arg, uint16_t blksz,
			   bool block_mode, uint32_t total_len,
			   const uint8_t *buf, uint32_t *resp_out)
{
	(void)ctx;
	(void)block_mode;

	int cmd_err = hal_send_cmd(NULL, 53U, arg, SDIO_RESP_SHORT_CRC, resp_out);
	if (cmd_err != SDIO_OK) {
		return cmd_err;
	}

	bool use_dma = sdio_should_use_dma((uintptr_t)buf, total_len);

	SDIO->ICR = SDIO_DATA_FLAGS_MASK;
	SDIO->DTIMER = SDIO_DTIMER_CYCLES;
	SDIO->DLEN = total_len;

	uint32_t dctrl = encode_dctrl_blksz(blksz) |
			 SDIO_DCTRL_SDIOEN |
			 SDIO_DCTRL_DTEN |
			 (use_dma ? SDIO_DCTRL_DMAEN : 0U);

	if (use_dma) {
		dma2_ch4_start((void *)(uintptr_t)buf, total_len >> 2, true);
		SDIO->DCTRL = dctrl;
	} else {
		/*
		 * Pre-pack up to 8 words (32 B, fits in 32-word TX FIFO) and push
		 * them atomically with DTEN=1 so byte packing or IRQ preemption
		 * cannot cause TXUNDERR on short polled CMD53 writes.
		 */
		uint32_t pre[8];
		uint32_t pre_bytes = (total_len < 32U) ? total_len : 32U;
		uint32_t pre_words = (pre_bytes + 3U) >> 2;
		uint32_t offset = 0U;

		for (uint32_t w = 0U; w < pre_words; w++) {
			uint32_t word = 0U;
			for (uint32_t b = 0U; b < 4U && offset < pre_bytes; b++) {
				word |= (uint32_t)buf[offset++] << (b * 8U);
			}
			pre[w] = word;
		}

		__disable_irq();
		SDIO->DCTRL = dctrl;
		for (uint32_t w = 0U; w < pre_words; w++) {
			SDIO->FIFO = pre[w];
		}
		__enable_irq();

		const uint32_t err_mask_polled = SDIO_STA_DCRCFAIL | SDIO_STA_DTIMEOUT |
						 SDIO_STA_TXUNDERR | SDIO_STA_STBITERR;
		uint32_t p_sta = 0U;
		uint32_t p_timeout = SDIO_DATA_POLL_TIMEOUT;
		while (offset < total_len && p_timeout-- > 0U) {
			p_sta = SDIO->STA;
			if ((p_sta & err_mask_polled) != 0U) {
				break;
			}
			if ((p_sta & SDIO_STA_TXFIFOF) == 0U) {
				uint32_t word = 0U;
				for (uint32_t b = 0U; b < 4U && offset < total_len; b++) {
					word |= (uint32_t)buf[offset++] << (b * 8U);
				}
				SDIO->FIFO = word;
			}
		}
	}

	const uint32_t err_mask = SDIO_STA_DCRCFAIL | SDIO_STA_DTIMEOUT |
				  SDIO_STA_TXUNDERR | SDIO_STA_STBITERR;
	uint32_t sta = 0U;
	uint32_t timeout = SDIO_DATA_POLL_TIMEOUT;

	while (timeout-- > 0U) {
		sta = SDIO->STA;
		if ((sta & err_mask) != 0U) {
			break;
		}
		if ((sta & SDIO_STA_DATAEND) != 0U && (sta & SDIO_STA_TXACT) == 0U) {
			break;
		}
	}

	uint32_t dcount = SDIO->DCOUNT;

	dma2_ch4_stop();
	SDIO->DCTRL = SDIO_DCTRL_SDIOEN;
	SDIO_DCTRL2 = 0U;
	sdio_clkcr_delay();
	SDIO->ICR = SDIO_DATA_FLAGS_MASK;

	if ((sta & err_mask) != 0U) {
		int err = map_data_error(sta);
		dbg_printf("sdio: CMD53 wr arg=%08x len=%u err=%d STA=%08x DCOUNT=%u\n",
			   (unsigned int)arg, (unsigned int)total_len, err,
			   (unsigned int)sta, (unsigned int)dcount);
		return err;
	}
	if ((sta & SDIO_STA_DATAEND) == 0U) {
		dbg_printf("sdio: CMD53 wr arg=%08x len=%u err=%d STA=%08x DCOUNT=%u\n",
			   (unsigned int)arg, (unsigned int)total_len, SDIO_ERR_DAT_TIMEOUT,
			   (unsigned int)sta, (unsigned int)dcount);
		return SDIO_ERR_DAT_TIMEOUT;
	}
	return SDIO_OK;
}

static void hal_mask_sdio_irq(void *ctx, bool enable)
{
	(void)ctx;
	if (enable) {
		SDIO->ICR = SDIO_STA_SDIOIT;
		SDIO->MASK |= SDIO_STA_SDIOIT;
	} else {
		SDIO->MASK &= ~SDIO_STA_SDIOIT;
	}
}

static bool hal_recheck_sdio_irq(void *ctx)
{
	(void)ctx;
	SDIO->ICR = SDIO_STA_SDIOIT;
	board_delay_us(5U);

	if ((SDIO->STA & SDIO_STA_SDIOIT) != 0U) {
		return true;
	}

	SDIO->MASK |= SDIO_STA_SDIOIT;
	return false;
}

static const sdio_hal_ops_t g_hal_ops = {
	.has_dctrl2       = hal_has_dctrl2,
	.set_reset        = hal_set_reset,
	.set_wake         = hal_set_wake,
	.get_busy         = hal_get_busy,
	.set_power        = hal_set_power,
	.set_clock_en     = hal_set_clock_en,
	.set_bus_width    = hal_set_bus_width,
	.set_clock        = hal_set_clock,
	.delay_ms         = hal_delay_ms,
	.millis           = hal_millis,
	.send_cmd         = hal_send_cmd,
	.cmd53_read       = hal_cmd53_read,
	.cmd53_write      = hal_cmd53_write,
	.mask_sdio_irq    = hal_mask_sdio_irq,
	.recheck_sdio_irq = hal_recheck_sdio_irq,
};

const sdio_hal_ops_t *sdio_hal_ops(void)
{
	return &g_hal_ops;
}
