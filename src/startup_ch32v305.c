/*
 * SPDX-License-Identifier: MIT
 *
 * Startup and PFIC vector table for CH32V305RBT6 (CH32V30x_D8C).
 * Adapted from ch32fun (ch32fun.c, Copyright (c) 2023-2024 CNLohr, et. al.).
 *
 * HPE (hardware prologue/epilogue stacking) is kept disabled in INTSYSCR
 * (0x804) so standard GCC __attribute__((interrupt)) handlers execute cleanly.
 */

#include "ch32v30x.h"

int main(void);
void DefaultIRQHandler(void);
void InterruptVector(void);
void handle_reset(void);

#define WEAK_IRQ __attribute__((section(".text.vector_handler"))) __attribute__((weak, alias("DefaultIRQHandler"))) __attribute__((used))

void NMI_Handler(void)                WEAK_IRQ;
void HardFault_Handler(void)          WEAK_IRQ;
void Ecall_M_Mode_Handler(void)       WEAK_IRQ;
void Ecall_U_Mode_Handler(void)       WEAK_IRQ;
void Break_Point_Handler(void)        WEAK_IRQ;
void SysTick_Handler(void)            WEAK_IRQ;
void SW_Handler(void)                 WEAK_IRQ;
void WWDG_IRQHandler(void)            WEAK_IRQ;
void PVD_IRQHandler(void)             WEAK_IRQ;
void TAMPER_IRQHandler(void)          WEAK_IRQ;
void RTC_IRQHandler(void)             WEAK_IRQ;
void FLASH_IRQHandler(void)           WEAK_IRQ;
void RCC_IRQHandler(void)             WEAK_IRQ;
void EXTI0_IRQHandler(void)           WEAK_IRQ;
void EXTI1_IRQHandler(void)           WEAK_IRQ;
void EXTI2_IRQHandler(void)           WEAK_IRQ;
void EXTI3_IRQHandler(void)           WEAK_IRQ;
void EXTI4_IRQHandler(void)           WEAK_IRQ;
void DMA1_Channel1_IRQHandler(void)   WEAK_IRQ;
void DMA1_Channel2_IRQHandler(void)   WEAK_IRQ;
void DMA1_Channel3_IRQHandler(void)   WEAK_IRQ;
void DMA1_Channel4_IRQHandler(void)   WEAK_IRQ;
void DMA1_Channel5_IRQHandler(void)   WEAK_IRQ;
void DMA1_Channel6_IRQHandler(void)   WEAK_IRQ;
void DMA1_Channel7_IRQHandler(void)   WEAK_IRQ;
void ADC1_2_IRQHandler(void)          WEAK_IRQ;
void USB_HP_CAN1_TX_IRQHandler(void)  WEAK_IRQ;
void USB_LP_CAN1_RX0_IRQHandler(void) WEAK_IRQ;
void CAN1_RX1_IRQHandler(void)        WEAK_IRQ;
void CAN1_SCE_IRQHandler(void)        WEAK_IRQ;
void EXTI9_5_IRQHandler(void)         WEAK_IRQ;
void TIM1_BRK_IRQHandler(void)        WEAK_IRQ;
void TIM1_UP_IRQHandler(void)         WEAK_IRQ;
void TIM1_TRG_COM_IRQHandler(void)    WEAK_IRQ;
void TIM1_CC_IRQHandler(void)         WEAK_IRQ;
void TIM2_IRQHandler(void)            WEAK_IRQ;
void TIM3_IRQHandler(void)            WEAK_IRQ;
void TIM4_IRQHandler(void)            WEAK_IRQ;
void I2C1_EV_IRQHandler(void)         WEAK_IRQ;
void I2C1_ER_IRQHandler(void)         WEAK_IRQ;
void I2C2_EV_IRQHandler(void)         WEAK_IRQ;
void I2C2_ER_IRQHandler(void)         WEAK_IRQ;
void SPI1_IRQHandler(void)            WEAK_IRQ;
void SPI2_IRQHandler(void)            WEAK_IRQ;
void USART1_IRQHandler(void)          WEAK_IRQ;
void USART2_IRQHandler(void)          WEAK_IRQ;
void USART3_IRQHandler(void)          WEAK_IRQ;
void EXTI15_10_IRQHandler(void)       WEAK_IRQ;
void RTCAlarm_IRQHandler(void)        WEAK_IRQ;
void USBWakeUp_IRQHandler(void)       WEAK_IRQ;
void TIM8_BRK_IRQHandler(void)        WEAK_IRQ;
void TIM8_UP_IRQHandler(void)         WEAK_IRQ;
void TIM8_TRG_COM_IRQHandler(void)    WEAK_IRQ;
void TIM8_CC_IRQHandler(void)         WEAK_IRQ;
void RNG_IRQHandler(void)             WEAK_IRQ;
void SDIO_IRQHandler(void)            WEAK_IRQ;
void TIM5_IRQHandler(void)            WEAK_IRQ;
void SPI3_IRQHandler(void)            WEAK_IRQ;
void UART4_IRQHandler(void)           WEAK_IRQ;
void UART5_IRQHandler(void)           WEAK_IRQ;
void TIM6_IRQHandler(void)            WEAK_IRQ;
void TIM7_IRQHandler(void)            WEAK_IRQ;
void DMA2_Channel1_IRQHandler(void)   WEAK_IRQ;
void DMA2_Channel2_IRQHandler(void)   WEAK_IRQ;
void DMA2_Channel3_IRQHandler(void)   WEAK_IRQ;
void DMA2_Channel4_IRQHandler(void)   WEAK_IRQ;
void DMA2_Channel5_IRQHandler(void)   WEAK_IRQ;
void ETH_IRQHandler(void)             WEAK_IRQ;
void ETHWakeUp_IRQHandler(void)       WEAK_IRQ;
void CAN2_TX_IRQHandler(void)         WEAK_IRQ;
void CAN2_RX0_IRQHandler(void)        WEAK_IRQ;
void CAN2_RX1_IRQHandler(void)        WEAK_IRQ;
void CAN2_SCE_IRQHandler(void)        WEAK_IRQ;
void USBFS_IRQHandler(void)           WEAK_IRQ;
void USBHSWakeUp_IRQHandler(void)     WEAK_IRQ;
void USBHS_IRQHandler(void)           WEAK_IRQ;
void DVP_IRQHandler(void)             WEAK_IRQ;
void UART6_IRQHandler(void)           WEAK_IRQ;
void UART7_IRQHandler(void)           WEAK_IRQ;
void UART8_IRQHandler(void)           WEAK_IRQ;
void TIM9_BRK_IRQHandler(void)        WEAK_IRQ;
void TIM9_UP_IRQHandler(void)         WEAK_IRQ;
void TIM9_TRG_COM_IRQHandler(void)    WEAK_IRQ;
void TIM9_CC_IRQHandler(void)         WEAK_IRQ;
void TIM10_BRK_IRQHandler(void)       WEAK_IRQ;
void TIM10_UP_IRQHandler(void)        WEAK_IRQ;
void TIM10_TRG_COM_IRQHandler(void)   WEAK_IRQ;
void TIM10_CC_IRQHandler(void)        WEAK_IRQ;
void DMA2_Channel6_IRQHandler(void)   WEAK_IRQ;
void DMA2_Channel7_IRQHandler(void)   WEAK_IRQ;
void DMA2_Channel8_IRQHandler(void)   WEAK_IRQ;
void DMA2_Channel9_IRQHandler(void)   WEAK_IRQ;
void DMA2_Channel10_IRQHandler(void)  WEAK_IRQ;
void DMA2_Channel11_IRQHandler(void)  WEAK_IRQ;

__attribute__((section(".text.vector_handler"), used))
void DefaultIRQHandler(void)
{
	while (1) {
	}
}

__attribute__((naked, section(".init"), used))
void InterruptVector(void)
{
	__asm volatile(DEFAULT_INTERRUPT_VECTOR_CONTENTS);
}

__attribute__((naked, section(".text.handle_reset"), used))
void handle_reset(void)
{
	__asm volatile(
		".option push\n"
		".option norelax\n"
		"	la	gp, __global_pointer$\n"
		".option pop\n"
		"	la	sp, _eusrstack\n"
#if __GNUC__ > 10
		".option arch, +zicsr\n"
#endif
		/* Copy .data from Flash to SRAM */
		"	la	a0, _data_lma\n"
		"	la	a1, _data_vma\n"
		"	la	a2, _edata\n"
		"	bgeu	a1, a2, 2f\n"
		"1:\n"
		"	lw	t0, 0(a0)\n"
		"	sw	t0, 0(a1)\n"
		"	addi	a0, a0, 4\n"
		"	addi	a1, a1, 4\n"
		"	bltu	a1, a2, 1b\n"
		"2:\n"
		/* Zero .bss */
		"	la	a0, _sbss\n"
		"	la	a1, _ebss\n"
		"	bgeu	a0, a1, 4f\n"
		"3:\n"
		"	sw	zero, 0(a0)\n"
		"	addi	a0, a0, 4\n"
		"	bltu	a0, a1, 3b\n"
		"4:\n"
		/* Enable QingKe pipelining and instruction prediction (CORE_CFGR 0xbc0) */
		"	li	t0, 0x1f\n"
		"	csrw	0xbc0, t0\n"
		/* Disable HPE and interrupt nesting (INTSYSCR 0x804 = 0) for standard GCC ISRs */
		"	csrw	0x804, zero\n"
		/* Machine mode, interrupts globally disabled until board_init completes */
		"	li	t0, 0x1800\n"
		"	csrw	mstatus, t0\n"
		/* Set PFIC vectored table mode: BASEADDR = InterruptVector, MODE = 3 */
		"	la	t0, InterruptVector\n"
		"	ori	t0, t0, 3\n"
		"	csrw	mtvec, t0\n"
		"	call	main\n"
		"5:\n"
		"	j	5b\n"
		:
		:
		: "memory");
}
