/*
 * Pure hardware-independent SDIO clock, block-size register encoding, and DMA helpers.
 */

#ifndef SDIO_HAL_MATH_H_
#define SDIO_HAL_MATH_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SDIO_HAL_HCLK_FULL_HZ           144000000U
#define SDIO_HAL_HCLK_DIV2_HZ           72000000U
#define SDIO_HAL_DIV2_THRESHOLD_HZ      560000U

#define SDIO_HAL_DCTRL_DBLOCKSIZE_SHIFT 4U
#define SDIO_HAL_DCTRL2_RANDOM_LEN_EN   (1U << 16)
#define SDIO_HAL_DCTRL2_DBLOCKSIZE2_MASK 0xFFFU

static inline void sdio_calc_clock(uint32_t req_hz, bool *hclk_div2_out,
				   uint32_t *clkdiv_out, uint32_t *actual_hz_out)
{
	if (req_hz == 0U) {
		req_hz = 400000U;
	}

	bool div2 = (req_hz <= SDIO_HAL_DIV2_THRESHOLD_HZ);
	uint32_t hclk = div2 ? SDIO_HAL_HCLK_DIV2_HZ : SDIO_HAL_HCLK_FULL_HZ;
	uint32_t ratio = (req_hz >= hclk) ? 1U : ((hclk + req_hz - 1U) / req_hz);
	uint32_t div = (ratio > 2U) ? (ratio - 2U) : 1U;
	if (div > 255U) {
		div = 255U;
	}

	if (hclk_div2_out != NULL) {
		*hclk_div2_out = div2;
	}
	if (clkdiv_out != NULL) {
		*clkdiv_out = div;
	}
	if (actual_hz_out != NULL) {
		*actual_hz_out = hclk / (div + 2U);
	}
}

static inline void sdio_encode_blksz_regs(uint16_t blksz,
					  uint32_t *dctrl_blksz_out,
					  uint32_t *dctrl2_out)
{
	if (blksz != 0U && (blksz & (blksz - 1U)) == 0U) {
		uint32_t pow = 0U;
		while ((1U << pow) < blksz && pow < 14U) {
			pow++;
		}
		*dctrl_blksz_out = pow << SDIO_HAL_DCTRL_DBLOCKSIZE_SHIFT;
		*dctrl2_out = 0U;
		return;
	}

	*dctrl_blksz_out = 0U;
	*dctrl2_out = SDIO_HAL_DCTRL2_RANDOM_LEN_EN |
		      ((uint32_t)blksz & SDIO_HAL_DCTRL2_DBLOCKSIZE2_MASK);
}

static inline bool sdio_should_use_dma(uintptr_t buf_addr, uint32_t total_len)
{
	return ((buf_addr & 3U) == 0U) &&
	       ((total_len & 3U) == 0U) &&
	       (total_len >= 16U);
}

#endif /* SDIO_HAL_MATH_H_ */
