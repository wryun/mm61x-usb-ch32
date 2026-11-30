/*
 * Host-native tests for pure SDIO clock divider, block-size register encoding, and DMA threshold.
 */

#include "sdio_hal_math.h"

#include <assert.h>
#include <stdio.h>

static void test_clock_calc(void)
{
	bool div2 = false;
	uint32_t div = 0U;
	uint32_t actual = 0U;

	/* 0 Hz defaults to 400 kHz under HCLK/2 = 72 MHz -> div = 178 */
	sdio_calc_clock(0U, &div2, &div, &actual);
	assert(div2 && div == 178U && actual == 400000U);

	/* Very low 100 kHz clamps to max CLKDIV=255 -> 72 MHz / 257 = ~280.1 kHz */
	sdio_calc_clock(100000U, &div2, &div, &actual);
	assert(div2 && div == 255U && actual == (72000000U / 257U));

	/* 400 kHz exact */
	sdio_calc_clock(400000U, &div2, &div, &actual);
	assert(div2 && div == 178U && actual == 400000U);

	/* 560 kHz boundary uses HCLK/2 */
	sdio_calc_clock(560000U, &div2, &div, &actual);
	assert(div2 && actual <= 560000U);

	/* Above 560 kHz switches to full 144 MHz HCLK (clamps at CLKDIV=255 -> 144M/257) */
	sdio_calc_clock(560001U, &div2, &div, &actual);
	assert(!div2 && div == 255U && actual == (144000000U / 257U));

	/* 600 kHz -> 144 MHz / 240 -> div = 238 */
	sdio_calc_clock(600000U, &div2, &div, &actual);
	assert(!div2 && div == 238U && actual == 600000U);

	/* 6 MHz -> 144 MHz / 24 -> div = 22 */
	sdio_calc_clock(6000000U, &div2, &div, &actual);
	assert(!div2 && div == 22U && actual == 6000000U);

	/* 12 MHz -> 144 MHz / 12 -> div = 10 */
	sdio_calc_clock(12000000U, &div2, &div, &actual);
	assert(!div2 && div == 10U && actual == 12000000U);

	/* 24 MHz -> 144 MHz / 6 -> div = 4 */
	sdio_calc_clock(24000000U, &div2, &div, &actual);
	assert(!div2 && div == 4U && actual == 24000000U);

	/* 25 MHz rounds up to integer divisor ceil(144/25)=6 -> div=4 -> 24 MHz (never overclocks) */
	sdio_calc_clock(25000000U, &div2, &div, &actual);
	assert(!div2 && div == 4U && actual == 24000000U);

	/* 48 MHz -> 144 MHz / 3 -> div = 1 (minimum practical CLKDIV=1) */
	sdio_calc_clock(48000000U, &div2, &div, &actual);
	assert(!div2 && div == 1U && actual == 48000000U);

	/* 50 MHz, 100 MHz, 200 MHz never overflow and clamp to div = 1 (48 MHz) */
	sdio_calc_clock(50000000U, &div2, &div, &actual);
	assert(!div2 && div == 1U && actual == 48000000U);

	sdio_calc_clock(100000000U, &div2, &div, &actual);
	assert(!div2 && div == 1U && actual == 48000000U);

	sdio_calc_clock(200000000U, &div2, &div, &actual);
	assert(!div2 && div == 1U && actual == 48000000U);
}

static void test_blksz_encoding(void)
{
	uint32_t dctrl = 0U;
	uint32_t dctrl2 = 0U;

	/* All power-of-2 block sizes 1..16384 use DCTRL.DBLOCKSIZE and DCTRL2=0 */
	for (uint32_t pow = 0U; pow <= 14U; pow++) {
		uint16_t blksz = (uint16_t)(1U << pow);
		sdio_encode_blksz_regs(blksz, &dctrl, &dctrl2);
		assert(dctrl == (pow << SDIO_HAL_DCTRL_DBLOCKSIZE_SHIFT));
		assert(dctrl2 == 0U);
	}

	/* Non-power-of-2 sizes use DCTRL2.RANDOM_LEN_EN and DCTRL.DBLOCKSIZE=0 */
	const uint16_t non_pow2[] = { 3U, 5U, 6U, 7U, 13U, 17U, 72U, 476U, 511U };
	for (size_t i = 0U; i < sizeof(non_pow2) / sizeof(non_pow2[0]); i++) {
		uint16_t blksz = non_pow2[i];
		sdio_encode_blksz_regs(blksz, &dctrl, &dctrl2);
		assert(dctrl == 0U);
		assert(dctrl2 == (SDIO_HAL_DCTRL2_RANDOM_LEN_EN | blksz));
	}
}

static void test_dma_eligibility(void)
{
	/* Requires 4-byte address alignment, 4-byte length alignment, and >= 16 bytes */
	assert(!sdio_should_use_dma(0x20000000U, 0U));
	assert(!sdio_should_use_dma(0x20000000U, 4U));
	assert(!sdio_should_use_dma(0x20000000U, 12U));
	assert(!sdio_should_use_dma(0x20000000U, 15U));
	assert(sdio_should_use_dma(0x20000000U, 16U));
	assert(!sdio_should_use_dma(0x20000000U, 17U));
	assert(sdio_should_use_dma(0x20000000U, 20U));
	assert(sdio_should_use_dma(0x20000000U, 512U));

	assert(!sdio_should_use_dma(0x20000001U, 16U));
	assert(!sdio_should_use_dma(0x20000002U, 512U));
	assert(!sdio_should_use_dma(0x20000003U, 512U));
}

int main(void)
{
	test_clock_calc();
	test_blksz_encoding();
	test_dma_eligibility();
	printf("All sdio_hal_math tests passed.\n");
	return 0;
}
