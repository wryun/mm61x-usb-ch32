/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * CH32V305RBT6 (CH32V30x_D8C) register compatibility wrapper over the
 * MIT-licensed ch32fun submodule (third_party/ch32fun/ch32fun/{ch32fun.h,ch32v30xhw.h}).
 * Also satisfies TinyUSB's <ch32v30x.h> include for OPT_MCU_CH32V307.
 */

#ifndef CH32V30X_H_
#define CH32V30X_H_

#include <stddef.h>
#include <stdint.h>

/* Provide a strict prototype before ch32fun.h's unprototyped `int main();` */
int main(void);

#include "ch32fun.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ESIG_UID_BASE 0x1FFFF7E8UL

/* -------------------------------------------------------------------------- */
/* RCC bit definitions                                                        */
/* -------------------------------------------------------------------------- */

#define RCC_CTLR_HSION             (1U << 0)
#define RCC_CTLR_HSEON             (1U << 16)
#define RCC_CTLR_HSERDY            (1U << 17)
#define RCC_CTLR_PLLON             (1U << 24)
#define RCC_CTLR_PLLRDY            (1U << 25)

#define RCC_CFGR0_SW_MASK          (3U << 0)
#define RCC_CFGR0_SW_PLL           (2U << 0)
#define RCC_CFGR0_SWS_MASK         (3U << 2)
#define RCC_CFGR0_SWS_PLL          (2U << 2)
#define RCC_CFGR0_HPRE_MASK        (0xFU << 4)
#define RCC_CFGR0_HPRE_DIV1        (0x0U << 4)
#define RCC_CFGR0_HPRE_DIV2        (0x8U << 4)
#define RCC_CFGR0_PPRE1_MASK       (7U << 8)
#define RCC_CFGR0_PPRE1_DIV2       (4U << 8)
#define RCC_CFGR0_PPRE2_MASK       (7U << 11)
#define RCC_CFGR0_PPRE2_DIV1       (0U << 11)
#define RCC_CFGR0_PLLSRC_HSE       (1U << 16)
#define RCC_CFGR0_PLLXTPRE_MASK    (1U << 17)
#define RCC_CFGR0_PLLMUL_MASK      (0xFU << 18)
/* On CH32V30x_D8C, PLLMUL = 0000 selects x18 (8 MHz * 18 = 144 MHz). */
#define RCC_CFGR0_PLLMUL18_D8C     (0x0U << 18)

#define RCC_AHBEN_DMA2             (1U << 1)
#define RCC_AHBEN_SDIO             (1U << 10)
#define RCC_AHBEN_USBHS            (1U << 11)

#define RCC_APB2EN_AFIO            (1U << 0)
#define RCC_APB2EN_GPIOA           (1U << 2)
#define RCC_APB2EN_GPIOB           (1U << 3)
#define RCC_APB2EN_GPIOC           (1U << 4)
#define RCC_APB2EN_GPIOD           (1U << 5)
#define RCC_APB2EN_USART1          (1U << 14)

#define RCC_CFGR2_USBPLL_DIV2      (1U << 24)
#define RCC_CFGR2_USBHSPLL_HSE     (0U << 27)
#define RCC_CFGR2_USBHSREF_4M      (1U << 28)
#define RCC_CFGR2_USBHSPHY_ALIVE   (1U << 30)
#define RCC_CFGR2_USBCLK48M_USBPHY (1U << 31)

/* -------------------------------------------------------------------------- */
/* GPIO configuration helper                                                  */
/* -------------------------------------------------------------------------- */

/* 4-bit CNF[1:0]|MODE[1:0] encodings */
#define GPIO_MODE_IN_FLOAT   0x4U
#define GPIO_MODE_IN_PUPD    0x8U
#define GPIO_MODE_OUT_PP_2M  0x2U
#define GPIO_MODE_OUT_OD_2M  0x6U
#define GPIO_MODE_OUT_PP_50M 0x3U
#define GPIO_MODE_OUT_OD_50M 0x7U
#define GPIO_MODE_AF_PP_50M  0xBU

static inline void gpio_config_pin(GPIO_TypeDef *port, uint32_t pin, uint32_t mode)
{
	if (pin < 8U) {
		uint32_t shift = pin * 4U;
		port->CFGLR = (port->CFGLR & ~(0xFU << shift)) | ((mode & 0xFU) << shift);
	} else {
		uint32_t shift = (pin - 8U) * 4U;
		port->CFGHR = (port->CFGHR & ~(0xFU << shift)) | ((mode & 0xFU) << shift);
	}
}

/* -------------------------------------------------------------------------- */
/* DMA2 (Channel 4 serves SDIO)                                               */
/* -------------------------------------------------------------------------- */

#define DMA2_FLAG_GIF4  (1U << 12)
#define DMA2_FLAG_TCIF4 (1U << 13)
#define DMA2_FLAG_HTIF4 (1U << 14)
#define DMA2_FLAG_TEIF4 (1U << 15)

#define DMA_CFGR_EN      (1U << 0)
#define DMA_CFGR_TCIE    (1U << 1)
#define DMA_CFGR_TEIE    (1U << 3)
#define DMA_CFGR_DIR_M2P (1U << 4)
#define DMA_CFGR_PINC    (1U << 6)
#define DMA_CFGR_MINC    (1U << 7)
#define DMA_CFGR_PSIZE32 (2U << 8)
#define DMA_CFGR_MSIZE32 (2U << 10)
#define DMA_CFGR_PL_HIGH (2U << 12)

/* -------------------------------------------------------------------------- */
/* SDIO bit definitions & WCH DCTRL2 (0x60) register                          */
/* -------------------------------------------------------------------------- */

/* ch32v30xhw.h leaves offset 0x60 inside RESERVED1; expose SDIO_DCTRL2 directly. */
#define SDIO_DCTRL2 (*(volatile uint32_t *)(SDIO_BASE + 0x60U))

#define SDIO_POWER_OFF 0x00U
#define SDIO_POWER_ON  0x03U

#define SDIO_CLKCR_CLKDIV_MASK 0xFFU
#define SDIO_CLKCR_CLKEN       (1U << 8)
#define SDIO_CLKCR_PWRSAV      (1U << 9)
#define SDIO_CLKCR_BYPASS      (1U << 10)
#define SDIO_CLKCR_WIDBUS_1B   (0U << 11)
#define SDIO_CLKCR_WIDBUS_4B   (1U << 11)
#define SDIO_CLKCR_WIDBUS_MASK (3U << 11)
#define SDIO_CLKCR_NEGEDGE     (1U << 13)
#define SDIO_CLKCR_HWFC_EN     (1U << 14)

#define SDIO_CMD_INDEX_MASK     0x3FU
#define SDIO_CMD_WAITRESP_NONE  (0U << 6)
#define SDIO_CMD_WAITRESP_SHORT (1U << 6)
#define SDIO_CMD_WAITRESP_LONG  (3U << 6)
#define SDIO_CMD_WAITINT        (1U << 8)
#define SDIO_CMD_WAITPEND       (1U << 9)
#define SDIO_CMD_CPSMEN         (1U << 10)
#define SDIO_CMD_SDIOSUSPEND    (1U << 11)

#define SDIO_DCTRL_DTEN             (1U << 0)
#define SDIO_DCTRL_DTDIR            (1U << 1)
#define SDIO_DCTRL_DTMODE           (1U << 2)
#define SDIO_DCTRL_DMAEN            (1U << 3)
#define SDIO_DCTRL_DBLOCKSIZE_SHIFT 4
#define SDIO_DCTRL_RWSTART          (1U << 8)
#define SDIO_DCTRL_RWSTOP           (1U << 9)
#define SDIO_DCTRL_RWMOD            (1U << 10)
#define SDIO_DCTRL_SDIOEN           (1U << 11)

#define SDIO_DCTRL2_DBLOCKSIZE2_MASK 0xFFFU
#define SDIO_DCTRL2_RANDOM_LEN_EN    (1U << 16)

#define SDIO_STA_CCRCFAIL (1U << 0)
#define SDIO_STA_DCRCFAIL (1U << 1)
#define SDIO_STA_CTIMEOUT (1U << 2)
#define SDIO_STA_DTIMEOUT (1U << 3)
#define SDIO_STA_TXUNDERR (1U << 4)
#define SDIO_STA_RXOVERR  (1U << 5)
#define SDIO_STA_CMDREND  (1U << 6)
#define SDIO_STA_CMDSENT  (1U << 7)
#define SDIO_STA_DATAEND  (1U << 8)
#define SDIO_STA_STBITERR (1U << 9)
#define SDIO_STA_DBCKEND  (1U << 10)
#define SDIO_STA_CMDACT   (1U << 11)
#define SDIO_STA_TXACT    (1U << 12)
#define SDIO_STA_RXACT    (1U << 13)
#define SDIO_STA_TXFIFOHE (1U << 14)
#define SDIO_STA_RXFIFOHF (1U << 15)
#define SDIO_STA_TXFIFOF  (1U << 16)
#define SDIO_STA_RXFIFOF  (1U << 17)
#define SDIO_STA_TXFIFOE  (1U << 18)
#define SDIO_STA_RXFIFOE  (1U << 19)
#define SDIO_STA_TXDAVL   (1U << 20)
#define SDIO_STA_RXDAVL   (1U << 21)
#define SDIO_STA_SDIOIT   (1U << 22)

#define SDIO_CMD_FLAGS_MASK \
	(SDIO_STA_CCRCFAIL | SDIO_STA_CTIMEOUT | SDIO_STA_CMDREND | SDIO_STA_CMDSENT)
#define SDIO_DATA_FLAGS_MASK \
	(SDIO_STA_DCRCFAIL | SDIO_STA_DTIMEOUT | SDIO_STA_TXUNDERR | \
	 SDIO_STA_RXOVERR | SDIO_STA_DATAEND | SDIO_STA_STBITERR | SDIO_STA_DBCKEND)

/* Compile-time layout verification against reference manual register offsets */
_Static_assert(offsetof(PFIC_Type, IENR) == 0x100U, "PFIC IENR offset mismatch");
_Static_assert(offsetof(PFIC_Type, IRER) == 0x180U, "PFIC IRER offset mismatch");
_Static_assert(offsetof(PFIC_Type, IPRIOR) == 0x400U, "PFIC IPRIOR offset mismatch");
_Static_assert(offsetof(SDIO_TypeDef, FIFO) == 0x80U, "SDIO FIFO offset mismatch");
_Static_assert(offsetof(USBHSD_TypeDef, UEP1_TX_DMA) == 0x5CU, "USBHSD UEP1_TX_DMA offset mismatch");
_Static_assert(offsetof(USBHSD_TypeDef, UEP0_MAX_LEN) == 0x98U, "USBHSD UEP0_MAX_LEN offset mismatch");
_Static_assert(offsetof(USBHSD_TypeDef, UEP0_TX_LEN) == 0xD8U, "USBHSD UEP0_TX_LEN offset mismatch");

void SysTick_Handler(void);
void SDIO_IRQHandler(void);
void USBHS_IRQHandler(void);

#ifdef __cplusplus
}
#endif

#endif /* CH32V30X_H_ */
