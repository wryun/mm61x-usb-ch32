/*
 * Self-contained register definitions for WCH CH32V305RBT6 (CH32V30x_D8C).
 * Also satisfies TinyUSB's <ch32v30x.h> include for OPT_MCU_CH32V307.
 */

#ifndef CH32V30X_H_
#define CH32V30X_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define __I  volatile const
#define __O  volatile
#define __IO volatile

typedef enum {
	SysTick_IRQn       = 12,
	SDIO_IRQn          = 65,
	DMA2_Channel4_IRQn = 75,
	USBFS_IRQn         = 83,
	USBHSWakeup_IRQn   = 84,
	USBHS_IRQn         = 85,
} IRQn_Type;

/* -------------------------------------------------------------------------- */
/* Core Peripherals: PFIC & SysTick                                           */
/* -------------------------------------------------------------------------- */

typedef struct {
	__I  uint32_t ISR[8];
	__I  uint32_t IPR[8];
	__IO uint32_t ITHRESDR;
	__IO uint32_t RESERVED;
	__IO uint32_t CFGR;
	__I  uint32_t GISR;
	__IO uint8_t  VTFIDR[4];
	uint8_t       RESERVED0[12];
	__IO uint32_t VTFADDR[4];
	uint8_t       RESERVED1[0x90];
	__O  uint32_t IENR[8];
	uint8_t       RESERVED2[0x60];
	__O  uint32_t IRER[8];
	uint8_t       RESERVED3[0x60];
	__O  uint32_t IPSR[8];
	uint8_t       RESERVED4[0x60];
	__O  uint32_t IPRR[8];
	uint8_t       RESERVED5[0x60];
	__IO uint32_t IACTR[8];
	uint8_t       RESERVED6[0xE0];
	__IO uint8_t  IPRIOR[256];
	uint8_t       RESERVED7[0x810];
	__IO uint32_t SCTLR;
} PFIC_Type;

typedef struct {
	__IO uint32_t CTLR;
	__IO uint32_t SR;
	__IO uint32_t CNTL;
	__IO uint32_t CNTH;
	__IO uint32_t CMPL;
	__IO uint32_t CMPH;
} SysTick_Type;

#define PFIC_BASE    0xE000E000UL
#define SYSTICK_BASE 0xE000F000UL

#define PFIC    ((PFIC_Type *)PFIC_BASE)
#define NVIC    PFIC
#define SysTick ((SysTick_Type *)SYSTICK_BASE)

static inline void __enable_irq(void)
{
	__asm volatile("csrs mstatus, %0" : : "r"(0x8U) : "memory");
}

static inline void __disable_irq(void)
{
	__asm volatile("csrc mstatus, %0\n\tfence.i" : : "r"(0x8U) : "memory");
}

static inline void NVIC_EnableIRQ(IRQn_Type irq)
{
	PFIC->IENR[(uint32_t)irq >> 5] = 1U << ((uint32_t)irq & 0x1FU);
}

static inline void NVIC_DisableIRQ(IRQn_Type irq)
{
	PFIC->IRER[(uint32_t)irq >> 5] = 1U << ((uint32_t)irq & 0x1FU);
	__asm volatile("fence.i" : : : "memory");
}

static inline void NVIC_SetPriority(IRQn_Type irq, uint8_t prio)
{
	PFIC->IPRIOR[(uint32_t)irq] = prio;
}

/* -------------------------------------------------------------------------- */
/* Memory-Mapped Peripheral Bases                                             */
/* -------------------------------------------------------------------------- */

#define PERIPH_BASE        0x40000000UL
#define APB2PERIPH_BASE    (PERIPH_BASE + 0x10000UL)
#define AHBPERIPH_BASE     (PERIPH_BASE + 0x20000UL)

#define GPIOA_BASE         (APB2PERIPH_BASE + 0x0800UL)
#define GPIOB_BASE         (APB2PERIPH_BASE + 0x0C00UL)
#define GPIOC_BASE         (APB2PERIPH_BASE + 0x1000UL)
#define GPIOD_BASE         (APB2PERIPH_BASE + 0x1400UL)
#define USART1_BASE        (APB2PERIPH_BASE + 0x3800UL)
#define SDIO_BASE          (APB2PERIPH_BASE + 0x8000UL)

#define DMA2_BASE          (AHBPERIPH_BASE + 0x0400UL)
#define DMA2_CHANNEL4_BASE (AHBPERIPH_BASE + 0x0444UL)
#define RCC_BASE           (AHBPERIPH_BASE + 0x1000UL)
#define USBHS_BASE         (AHBPERIPH_BASE + 0x3400UL)
#define ESIG_UID_BASE      0x1FFFF7E8UL

/* -------------------------------------------------------------------------- */
/* RCC                                                                        */
/* -------------------------------------------------------------------------- */

typedef struct {
	__IO uint32_t CTLR;
	__IO uint32_t CFGR0;
	__IO uint32_t INTR;
	__IO uint32_t APB2PRSTR;
	__IO uint32_t APB1PRSTR;
	__IO uint32_t AHBPCENR;
	__IO uint32_t APB2PCENR;
	__IO uint32_t APB1PCENR;
	__IO uint32_t BDCTLR;
	__IO uint32_t RSTSCKR;
	__IO uint32_t AHBRSTR;
	__IO uint32_t CFGR2;
} RCC_TypeDef;

#define RCC ((RCC_TypeDef *)RCC_BASE)

#define RCC_CTLR_HSION              (1U << 0)
#define RCC_CTLR_HSEON              (1U << 16)
#define RCC_CTLR_HSERDY             (1U << 17)
#define RCC_CTLR_PLLON              (1U << 24)
#define RCC_CTLR_PLLRDY             (1U << 25)

#define RCC_CFGR0_SW_MASK           (3U << 0)
#define RCC_CFGR0_SW_PLL            (2U << 0)
#define RCC_CFGR0_SWS_MASK          (3U << 2)
#define RCC_CFGR0_SWS_PLL           (2U << 2)
#define RCC_CFGR0_HPRE_MASK         (0xFU << 4)
#define RCC_CFGR0_HPRE_DIV1         (0x0U << 4)
#define RCC_CFGR0_HPRE_DIV2         (0x8U << 4)
#define RCC_CFGR0_PPRE1_MASK        (7U << 8)
#define RCC_CFGR0_PPRE1_DIV2        (4U << 8)
#define RCC_CFGR0_PPRE2_MASK        (7U << 11)
#define RCC_CFGR0_PPRE2_DIV1        (0U << 11)
#define RCC_CFGR0_PLLSRC_HSE        (1U << 16)
#define RCC_CFGR0_PLLXTPRE_MASK     (1U << 17)
#define RCC_CFGR0_PLLMUL_MASK       (0xFU << 18)
/* On CH32V30x_D8C, PLLMUL = 0000 selects x18 (8 MHz * 18 = 144 MHz). */
#define RCC_CFGR0_PLLMUL18_D8C      (0x0U << 18)

#define RCC_AHBEN_DMA2              (1U << 1)
#define RCC_AHBEN_SDIO              (1U << 10)
#define RCC_AHBEN_USBHS             (1U << 11)

#define RCC_APB2EN_AFIO             (1U << 0)
#define RCC_APB2EN_GPIOA            (1U << 2)
#define RCC_APB2EN_GPIOB            (1U << 3)
#define RCC_APB2EN_GPIOC            (1U << 4)
#define RCC_APB2EN_GPIOD            (1U << 5)
#define RCC_APB2EN_USART1           (1U << 14)

#define RCC_CFGR2_USBPLL_DIV2       (1U << 24)
#define RCC_CFGR2_USBHSPLL_HSE      (0U << 27)
#define RCC_CFGR2_USBHSREF_4M       (1U << 28)
#define RCC_CFGR2_USBHSPHY_ALIVE    (1U << 30)
#define RCC_CFGR2_USBCLK48M_USBPHY  (1U << 31)

/* -------------------------------------------------------------------------- */
/* GPIO                                                                       */
/* -------------------------------------------------------------------------- */

typedef struct {
	__IO uint32_t CFGLR;
	__IO uint32_t CFGHR;
	__IO uint32_t INDR;
	__IO uint32_t OUTDR;
	__IO uint32_t BSHR;
	__IO uint32_t BCR;
	__IO uint32_t LCKR;
} GPIO_TypeDef;

#define GPIOA ((GPIO_TypeDef *)GPIOA_BASE)
#define GPIOB ((GPIO_TypeDef *)GPIOB_BASE)
#define GPIOC ((GPIO_TypeDef *)GPIOC_BASE)
#define GPIOD ((GPIO_TypeDef *)GPIOD_BASE)

/* 4-bit CNF[1:0]|MODE[1:0] encodings */
#define GPIO_MODE_IN_FLOAT    0x4U
#define GPIO_MODE_IN_PUPD     0x8U
#define GPIO_MODE_OUT_PP_2M   0x2U
#define GPIO_MODE_OUT_OD_2M   0x6U
#define GPIO_MODE_OUT_PP_50M  0x3U
#define GPIO_MODE_OUT_OD_50M  0x7U
#define GPIO_MODE_AF_PP_50M   0xBU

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
/* USART1                                                                     */
/* -------------------------------------------------------------------------- */

typedef struct {
	__IO uint16_t STATR;
	uint16_t      RESERVED0;
	__IO uint16_t DATAR;
	uint16_t      RESERVED1;
	__IO uint16_t BRR;
	uint16_t      RESERVED2;
	__IO uint16_t CTLR1;
	uint16_t      RESERVED3;
	__IO uint16_t CTLR2;
	uint16_t      RESERVED4;
	__IO uint16_t CTLR3;
	uint16_t      RESERVED5;
	__IO uint16_t GPR;
	uint16_t      RESERVED6;
	__IO uint16_t CTLR4;
	uint16_t      RESERVED7;
} USART_TypeDef;

#define USART1 ((USART_TypeDef *)USART1_BASE)

#define USART_STATR_TC        (1U << 6)
#define USART_STATR_TXE       (1U << 7)
#define USART_CTLR1_TE        (1U << 3)
#define USART_CTLR1_UE        (1U << 13)

/* -------------------------------------------------------------------------- */
/* DMA2 (Channel 4 serves SDIO)                                               */
/* -------------------------------------------------------------------------- */

typedef struct {
	__IO uint32_t INTFR;
	__IO uint32_t INTFCR;
} DMA_TypeDef;

typedef struct {
	__IO uint32_t CFGR;
	__IO uint32_t CNTR;
	__IO uint32_t PADDR;
	__IO uint32_t MADDR;
} DMA_Channel_TypeDef;

#define DMA2          ((DMA_TypeDef *)DMA2_BASE)
#define DMA2_Channel4 ((DMA_Channel_TypeDef *)DMA2_CHANNEL4_BASE)

#define DMA2_FLAG_GIF4   (1U << 12)
#define DMA2_FLAG_TCIF4  (1U << 13)
#define DMA2_FLAG_HTIF4  (1U << 14)
#define DMA2_FLAG_TEIF4  (1U << 15)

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
/* SDIO                                                                       */
/* -------------------------------------------------------------------------- */

typedef struct {
	__IO uint32_t POWER;
	__IO uint32_t CLKCR;
	__IO uint32_t ARG;
	__IO uint32_t CMD;
	__I  uint32_t RESPCMD;
	__I  uint32_t RESP1;
	__I  uint32_t RESP2;
	__I  uint32_t RESP3;
	__I  uint32_t RESP4;
	__IO uint32_t DTIMER;
	__IO uint32_t DLEN;
	__IO uint32_t DCTRL;
	__I  uint32_t DCOUNT;
	__I  uint32_t STA;
	__IO uint32_t ICR;
	__IO uint32_t MASK;
	uint32_t      RESERVED0[2];
	__I  uint32_t FIFOCNT;
	uint32_t      RESERVED1[5];
	__IO uint32_t DCTRL2;
	uint32_t      RESERVED2[7];
	__IO uint32_t FIFO;
} SDIO_TypeDef;

#define SDIO ((SDIO_TypeDef *)SDIO_BASE)

#define SDIO_POWER_OFF          0x00U
#define SDIO_POWER_ON           0x03U

#define SDIO_CLKCR_CLKDIV_MASK  0xFFU
#define SDIO_CLKCR_CLKEN        (1U << 8)
#define SDIO_CLKCR_PWRSAV       (1U << 9)
#define SDIO_CLKCR_BYPASS       (1U << 10)
#define SDIO_CLKCR_WIDBUS_1B    (0U << 11)
#define SDIO_CLKCR_WIDBUS_4B    (1U << 11)
#define SDIO_CLKCR_WIDBUS_MASK  (3U << 11)
#define SDIO_CLKCR_NEGEDGE      (1U << 13)
#define SDIO_CLKCR_HWFC_EN      (1U << 14)

#define SDIO_CMD_INDEX_MASK     0x3FU
#define SDIO_CMD_WAITRESP_NONE  (0U << 6)
#define SDIO_CMD_WAITRESP_SHORT (1U << 6)
#define SDIO_CMD_WAITRESP_LONG  (3U << 6)
#define SDIO_CMD_WAITINT        (1U << 8)
#define SDIO_CMD_WAITPEND       (1U << 9)
#define SDIO_CMD_CPSMEN         (1U << 10)
#define SDIO_CMD_SDIOSUSPEND    (1U << 11)

#define SDIO_DCTRL_DTEN         (1U << 0)
#define SDIO_DCTRL_DTDIR        (1U << 1)
#define SDIO_DCTRL_DTMODE       (1U << 2)
#define SDIO_DCTRL_DMAEN        (1U << 3)
#define SDIO_DCTRL_DBLOCKSIZE_SHIFT 4
#define SDIO_DCTRL_RWSTART      (1U << 8)
#define SDIO_DCTRL_RWSTOP       (1U << 9)
#define SDIO_DCTRL_RWMOD        (1U << 10)
#define SDIO_DCTRL_SDIOEN       (1U << 11)

#define SDIO_DCTRL2_DBLOCKSIZE2_MASK 0xFFFU
#define SDIO_DCTRL2_RANDOM_LEN_EN    (1U << 16)

#define SDIO_STA_CCRCFAIL       (1U << 0)
#define SDIO_STA_DCRCFAIL       (1U << 1)
#define SDIO_STA_CTIMEOUT       (1U << 2)
#define SDIO_STA_DTIMEOUT       (1U << 3)
#define SDIO_STA_TXUNDERR       (1U << 4)
#define SDIO_STA_RXOVERR        (1U << 5)
#define SDIO_STA_CMDREND        (1U << 6)
#define SDIO_STA_CMDSENT        (1U << 7)
#define SDIO_STA_DATAEND        (1U << 8)
#define SDIO_STA_STBITERR       (1U << 9)
#define SDIO_STA_DBCKEND        (1U << 10)
#define SDIO_STA_CMDACT         (1U << 11)
#define SDIO_STA_TXACT          (1U << 12)
#define SDIO_STA_RXACT          (1U << 13)
#define SDIO_STA_TXFIFOHE       (1U << 14)
#define SDIO_STA_RXFIFOHF       (1U << 15)
#define SDIO_STA_TXFIFOF        (1U << 16)
#define SDIO_STA_RXFIFOF        (1U << 17)
#define SDIO_STA_TXFIFOE        (1U << 18)
#define SDIO_STA_RXFIFOE        (1U << 19)
#define SDIO_STA_TXDAVL         (1U << 20)
#define SDIO_STA_RXDAVL         (1U << 21)
#define SDIO_STA_SDIOIT         (1U << 22)

#define SDIO_CMD_FLAGS_MASK \
	(SDIO_STA_CCRCFAIL | SDIO_STA_CTIMEOUT | SDIO_STA_CMDREND | SDIO_STA_CMDSENT)
#define SDIO_DATA_FLAGS_MASK \
	(SDIO_STA_DCRCFAIL | SDIO_STA_DTIMEOUT | SDIO_STA_TXUNDERR | \
	 SDIO_STA_RXOVERR | SDIO_STA_DATAEND | SDIO_STA_STBITERR | SDIO_STA_DBCKEND)

/* -------------------------------------------------------------------------- */
/* USBHS Device Controller (used by TinyUSB dcd_wch_usbhs_v1.c)               */
/* -------------------------------------------------------------------------- */

typedef struct {
	__IO uint8_t  CONTROL;
	__IO uint8_t  HOST_CTRL;
	__IO uint8_t  INT_EN;
	__IO uint8_t  DEV_AD;
	__IO uint16_t FRAME_NO;
	__IO uint8_t  SUSPEND;
	__IO uint8_t  RESERVED0;
	__IO uint8_t  SPEED_TYPE;
	__IO uint8_t  MIS_ST;
	__IO uint8_t  INT_FG;
	__IO uint8_t  INT_ST;
	__IO uint16_t RX_LEN;
	__IO uint16_t RESERVED1;
	__IO uint32_t ENDP_CONFIG;
	__IO uint32_t ENDP_TYPE;
	__IO uint32_t BUF_MODE;
	__IO uint32_t UEP0_DMA;
	__IO uint32_t UEP1_RX_DMA;
	__IO uint32_t UEP2_RX_DMA;
	__IO uint32_t UEP3_RX_DMA;
	__IO uint32_t UEP4_RX_DMA;
	__IO uint32_t UEP5_RX_DMA;
	__IO uint32_t UEP6_RX_DMA;
	__IO uint32_t UEP7_RX_DMA;
	__IO uint32_t UEP8_RX_DMA;
	__IO uint32_t UEP9_RX_DMA;
	__IO uint32_t UEP10_RX_DMA;
	__IO uint32_t UEP11_RX_DMA;
	__IO uint32_t UEP12_RX_DMA;
	__IO uint32_t UEP13_RX_DMA;
	__IO uint32_t UEP14_RX_DMA;
	__IO uint32_t UEP15_RX_DMA;
	__IO uint32_t UEP1_TX_DMA;
	__IO uint32_t UEP2_TX_DMA;
	__IO uint32_t UEP3_TX_DMA;
	__IO uint32_t UEP4_TX_DMA;
	__IO uint32_t UEP5_TX_DMA;
	__IO uint32_t UEP6_TX_DMA;
	__IO uint32_t UEP7_TX_DMA;
	__IO uint32_t UEP8_TX_DMA;
	__IO uint32_t UEP9_TX_DMA;
	__IO uint32_t UEP10_TX_DMA;
	__IO uint32_t UEP11_TX_DMA;
	__IO uint32_t UEP12_TX_DMA;
	__IO uint32_t UEP13_TX_DMA;
	__IO uint32_t UEP14_TX_DMA;
	__IO uint32_t UEP15_TX_DMA;
	__IO uint16_t UEP0_MAX_LEN;
	__IO uint16_t RESERVED2;
	__IO uint16_t UEP1_MAX_LEN;
	__IO uint16_t RESERVED3;
	__IO uint16_t UEP2_MAX_LEN;
	__IO uint16_t RESERVED4;
	__IO uint16_t UEP3_MAX_LEN;
	__IO uint16_t RESERVED5;
	__IO uint16_t UEP4_MAX_LEN;
	__IO uint16_t RESERVED6;
	__IO uint16_t UEP5_MAX_LEN;
	__IO uint16_t RESERVED7;
	__IO uint16_t UEP6_MAX_LEN;
	__IO uint16_t RESERVED8;
	__IO uint16_t UEP7_MAX_LEN;
	__IO uint16_t RESERVED9;
	__IO uint16_t UEP8_MAX_LEN;
	__IO uint16_t RESERVED10;
	__IO uint16_t UEP9_MAX_LEN;
	__IO uint16_t RESERVED11;
	__IO uint16_t UEP10_MAX_LEN;
	__IO uint16_t RESERVED12;
	__IO uint16_t UEP11_MAX_LEN;
	__IO uint16_t RESERVED13;
	__IO uint16_t UEP12_MAX_LEN;
	__IO uint16_t RESERVED14;
	__IO uint16_t UEP13_MAX_LEN;
	__IO uint16_t RESERVED15;
	__IO uint16_t UEP14_MAX_LEN;
	__IO uint16_t RESERVED16;
	__IO uint16_t UEP15_MAX_LEN;
	__IO uint16_t RESERVED17;
	__IO uint16_t UEP0_TX_LEN;
	__IO uint8_t  UEP0_TX_CTRL;
	__IO uint8_t  UEP0_RX_CTRL;
	__IO uint16_t UEP1_TX_LEN;
	__IO uint8_t  UEP1_TX_CTRL;
	__IO uint8_t  UEP1_RX_CTRL;
	__IO uint16_t UEP2_TX_LEN;
	__IO uint8_t  UEP2_TX_CTRL;
	__IO uint8_t  UEP2_RX_CTRL;
	__IO uint16_t UEP3_TX_LEN;
	__IO uint8_t  UEP3_TX_CTRL;
	__IO uint8_t  UEP3_RX_CTRL;
	__IO uint16_t UEP4_TX_LEN;
	__IO uint8_t  UEP4_TX_CTRL;
	__IO uint8_t  UEP4_RX_CTRL;
	__IO uint16_t UEP5_TX_LEN;
	__IO uint8_t  UEP5_TX_CTRL;
	__IO uint8_t  UEP5_RX_CTRL;
	__IO uint16_t UEP6_TX_LEN;
	__IO uint8_t  UEP6_TX_CTRL;
	__IO uint8_t  UEP6_RX_CTRL;
	__IO uint16_t UEP7_TX_LEN;
	__IO uint8_t  UEP7_TX_CTRL;
	__IO uint8_t  UEP7_RX_CTRL;
	__IO uint16_t UEP8_TX_LEN;
	__IO uint8_t  UEP8_TX_CTRL;
	__IO uint8_t  UEP8_RX_CTRL;
	__IO uint16_t UEP9_TX_LEN;
	__IO uint8_t  UEP9_TX_CTRL;
	__IO uint8_t  UEP9_RX_CTRL;
	__IO uint16_t UEP10_TX_LEN;
	__IO uint8_t  UEP10_TX_CTRL;
	__IO uint8_t  UEP10_RX_CTRL;
	__IO uint16_t UEP11_TX_LEN;
	__IO uint8_t  UEP11_TX_CTRL;
	__IO uint8_t  UEP11_RX_CTRL;
	__IO uint16_t UEP12_TX_LEN;
	__IO uint8_t  UEP12_TX_CTRL;
	__IO uint8_t  UEP12_RX_CTRL;
	__IO uint16_t UEP13_TX_LEN;
	__IO uint8_t  UEP13_TX_CTRL;
	__IO uint8_t  UEP13_RX_CTRL;
	__IO uint16_t UEP14_TX_LEN;
	__IO uint8_t  UEP14_TX_CTRL;
	__IO uint8_t  UEP14_RX_CTRL;
	__IO uint16_t UEP15_TX_LEN;
	__IO uint8_t  UEP15_TX_CTRL;
	__IO uint8_t  UEP15_RX_CTRL;
} USBHSD_TypeDef;

#define USBHSD ((USBHSD_TypeDef *)USBHS_BASE)

#define USBHS_UH_REMOTE_WKUP (1U << 3)

/* Compile-time layout verification against reference manual register offsets */
_Static_assert(offsetof(PFIC_Type, IENR) == 0x100U, "PFIC IENR offset mismatch");
_Static_assert(offsetof(PFIC_Type, IRER) == 0x180U, "PFIC IRER offset mismatch");
_Static_assert(offsetof(PFIC_Type, IPRIOR) == 0x400U, "PFIC IPRIOR offset mismatch");
_Static_assert(offsetof(SDIO_TypeDef, DCTRL2) == 0x60U, "SDIO DCTRL2 offset mismatch");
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
