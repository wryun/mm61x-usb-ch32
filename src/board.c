/*
 * Board initialization, clocks, SysTick, GPIO (RESET_N, MM_WAKE, MM_BUSY), and debug UART.
 */

#include "board.h"
#include "ch32v30x.h"

static volatile uint32_t g_millis;
static uint32_t g_hclk_hz = BOARD_SYSCLK_HZ;
static bool g_hclk_div2;

__attribute__((interrupt, used)) void SysTick_Handler(void)
{
	SysTick->SR = 0U;
	g_millis++;
}

uint32_t tusb_time_millis_api(void)
{
	return g_millis;
}

uint32_t board_millis(void)
{
	return g_millis;
}

uint32_t board_hclk_hz(void)
{
	return g_hclk_hz;
}

static void systick_configure(uint32_t hclk_hz)
{
	SysTick->CTLR = 0U;
	SysTick->SR = 0U;
	SysTick->CNT = 0ULL;
	SysTick->CMP = (uint64_t)((hclk_hz / 1000U) - 1U);
	/* STE (bit 0) | STIE (bit 1) | STCLK=HCLK (bit 2) | STRE auto-reload (bit 3) */
	SysTick->CTLR = 0xFU;
}

static void uart_update_baud(uint32_t pclk2_hz)
{
#if DEBUG_UART
	if ((USART1->CTLR1 & USART_CTLR1_UE) != 0U) {
		/* Wait for any active byte to finish shifting before changing BRR */
		while ((USART1->STATR & USART_STATR_TC) == 0U) {
		}
		USART1->BRR = (uint16_t)((pclk2_hz + (BOARD_UART_BAUD / 2U)) / BOARD_UART_BAUD);
	}
#else
	(void)pclk2_hz;
#endif
}

static void clock_init(void)
{
	/* Ensure HSI is on before touching PLL */
	RCC->CTLR |= RCC_CTLR_HSION;
	RCC->CFGR0 &= ~0x007FFFFFU;
	RCC->CTLR &= ~(RCC_CTLR_HSEON | RCC_CTLR_PLLON);
	RCC->CFGR2 = 0U;

	/* Start 8 MHz HSE crystal */
	RCC->CTLR |= RCC_CTLR_HSEON;
	while ((RCC->CTLR & RCC_CTLR_HSERDY) == 0U) {
	}

	/* HCLK = SYSCLK, PCLK2 = HCLK, PCLK1 = HCLK/2, PLL = HSE * 18 = 144 MHz */
	RCC->CFGR0 = RCC_CFGR0_HPRE_DIV1 |
		     RCC_CFGR0_PPRE2_DIV1 |
		     RCC_CFGR0_PPRE1_DIV2 |
		     RCC_CFGR0_PLLSRC_HSE |
		     RCC_CFGR0_PLLMUL18_D8C;

	RCC->CTLR |= RCC_CTLR_PLLON;
	while ((RCC->CTLR & RCC_CTLR_PLLRDY) == 0U) {
	}

	RCC->CFGR0 = (RCC->CFGR0 & ~RCC_CFGR0_SW_MASK) | RCC_CFGR0_SW_PLL;
	while ((RCC->CFGR0 & RCC_CFGR0_SWS_MASK) != RCC_CFGR0_SWS_PLL) {
	}

	g_hclk_hz = BOARD_SYSCLK_HZ;
	g_hclk_div2 = false;

	/* USBHS PHY PLL: HSE (8 MHz) / 2 = 4 MHz ref -> 480 MHz, 48 MHz from USBPHY */
	RCC->CFGR2 = RCC_CFGR2_USBCLK48M_USBPHY |
		     RCC_CFGR2_USBHSPHY_ALIVE |
		     RCC_CFGR2_USBHSREF_4M |
		     RCC_CFGR2_USBHSPLL_HSE |
		     RCC_CFGR2_USBPLL_DIV2;

	/* Enable AHB clocks for USBHS, SDIO, and DMA2 */
	RCC->AHBPCENR |= RCC_AHBEN_USBHS | RCC_AHBEN_SDIO | RCC_AHBEN_DMA2;

	/* Enable APB2 clocks for GPIOA..D, AFIO, and USART1 */
	RCC->APB2PCENR |= RCC_APB2EN_AFIO |
			  RCC_APB2EN_GPIOA | RCC_APB2EN_GPIOB |
			  RCC_APB2EN_GPIOC | RCC_APB2EN_GPIOD |
			  RCC_APB2EN_USART1;
}

void board_set_hclk_div2(bool div2)
{
	if (div2 == g_hclk_div2) {
		return;
	}

	g_hclk_div2 = div2;
	g_hclk_hz = div2 ? (BOARD_SYSCLK_HZ / 2U) : BOARD_SYSCLK_HZ;

	RCC->CFGR0 = (RCC->CFGR0 & ~RCC_CFGR0_HPRE_MASK) |
		     (div2 ? RCC_CFGR0_HPRE_DIV2 : RCC_CFGR0_HPRE_DIV1);

	systick_configure(g_hclk_hz);
	uart_update_baud(g_hclk_hz);
}

void board_init(void)
{
	clock_init();

	/* PB0: RESET_N open-drain, initially driven LOW (asserted) */
	GPIOB->BCR = 1U << BOARD_RESET_PIN;
	gpio_config_pin(GPIOB, BOARD_RESET_PIN, GPIO_MODE_OUT_OD_2M);

	/* PB1: MM_WAKE push-pull output, initialized HIGH (keep MM6108 awake) */
	GPIOB->BSHR = 1U << BOARD_WAKE_PIN;
	gpio_config_pin(GPIOB, BOARD_WAKE_PIN, GPIO_MODE_OUT_PP_2M);

	/* PB10: MM_BUSY input with internal pull-down (or pull-up when active-LOW) */
#if BOARD_BUSY_ACTIVE_LOW
	GPIOB->BSHR = 1U << BOARD_BUSY_PIN;
#else
	GPIOB->BCR = 1U << BOARD_BUSY_PIN;
#endif
	gpio_config_pin(GPIOB, BOARD_BUSY_PIN, GPIO_MODE_IN_PUPD);

#if DEBUG_UART
	gpio_config_pin(GPIOA, BOARD_UART_TX_PIN, GPIO_MODE_AF_PP_50M);
	USART1->CTLR2 = 0U;
	USART1->CTLR3 = 0U;
	USART1->BRR = (uint16_t)((g_hclk_hz + (BOARD_UART_BAUD / 2U)) / BOARD_UART_BAUD);
	USART1->CTLR1 = USART_CTLR1_UE | USART_CTLR1_TE;
#endif

	systick_configure(g_hclk_hz);
	NVIC_EnableIRQ(SysTick_IRQn);
}

void board_delay_ms(uint32_t ms)
{
	uint32_t start = g_millis;

	while ((uint32_t)(g_millis - start) < ms) {
	}
}

static inline uint32_t systick_cntl(void)
{
	return *(volatile const uint32_t *)&SysTick->CNT;
}

void board_delay_us(uint32_t us)
{
	/* SysTick up-counts 0..reload-1 at g_hclk_hz and wraps every 1 ms. */
	uint32_t ticks_per_us = g_hclk_hz / 1000000U;
	uint32_t reload = g_hclk_hz / 1000U;
	uint32_t remaining = us * ticks_per_us;
	uint32_t prev = systick_cntl();

	while (remaining > 0U) {
		uint32_t now = systick_cntl();
		uint32_t delta = (now >= prev) ? (now - prev) : (reload - prev + now);
		if (delta >= remaining) {
			break;
		}
		if (delta > 0U) {
			remaining -= delta;
			prev = now;
		}
	}
}

void board_set_card_reset(bool asserted)
{
	if (asserted) {
		GPIOB->BCR = 1U << BOARD_RESET_PIN;
		gpio_config_pin(GPIOB, BOARD_RESET_PIN, GPIO_MODE_OUT_OD_2M);
	} else {
		/*
		 * MMECH06 has a 100k + 2.2 uF RC network on RESET_N (tau = 220 ms).
		 * Actively drive HIGH briefly to charge C7 before releasing PB0 to open-drain.
		 */
		GPIOB->BSHR = 1U << BOARD_RESET_PIN;
		gpio_config_pin(GPIOB, BOARD_RESET_PIN, GPIO_MODE_OUT_PP_2M);
		board_delay_ms(10U);
		gpio_config_pin(GPIOB, BOARD_RESET_PIN, GPIO_MODE_OUT_OD_2M);
	}
}

void board_set_mm_wake(bool high)
{
	if (high) {
		GPIOB->BSHR = 1U << BOARD_WAKE_PIN;
	} else {
		GPIOB->BCR = 1U << BOARD_WAKE_PIN;
	}
}

bool board_get_mm_busy(void)
{
	bool pin_high = (GPIOB->INDR & (1U << BOARD_BUSY_PIN)) != 0U;

#if BOARD_BUSY_ACTIVE_LOW
	return !pin_high;
#else
	return pin_high;
#endif
}

void board_uart_putc(char ch)
{
#if DEBUG_UART
	while ((USART1->STATR & USART_STATR_TXE) == 0U) {
	}
	USART1->DATAR = (uint16_t)(uint8_t)ch;
#else
	(void)ch;
#endif
}

void board_read_uid(uint32_t uid[3])
{
	volatile const uint32_t *esig = (volatile const uint32_t *)ESIG_UID_BASE;

	uid[0] = esig[0];
	uid[1] = esig[1];
	uid[2] = esig[2];
}
