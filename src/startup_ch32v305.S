/*
 * Startup and PFIC vector table for CH32V305RBT6 (CH32V30x_D8C).
 *
 * HPE (hardware prologue/epilogue stacking) is kept disabled in INTSYSCR
 * (0x804) so standard GCC __attribute__((interrupt)) handlers execute cleanly.
 */

	.section .init, "ax", @progbits
	.global _start
	.align 2
_start:
	j	handle_reset

	.section .vector, "ax", @progbits
	.align 2
_vector_base:
	.option push
	.option norvc
	.word _start                    /*  0: Reset */
	.word 0                         /*  1 */
	.word NMI_Handler               /*  2: NMI */
	.word HardFault_Handler         /*  3: Hard Fault */
	.word 0                         /*  4 */
	.word Ecall_M_Mode_Handler      /*  5: Ecall M Mode */
	.word 0                         /*  6 */
	.word 0                         /*  7 */
	.word Ecall_U_Mode_Handler      /*  8: Ecall U Mode */
	.word Break_Point_Handler       /*  9: Break Point */
	.word 0                         /* 10 */
	.word 0                         /* 11 */
	.word SysTick_Handler           /* 12: SysTick */
	.word 0                         /* 13 */
	.word SW_Handler                /* 14: Software */
	.word 0                         /* 15 */
	/* External Interrupts (16..103) */
	.word WWDG_IRQHandler           /* 16 */
	.word PVD_IRQHandler            /* 17 */
	.word TAMPER_IRQHandler         /* 18 */
	.word RTC_IRQHandler            /* 19 */
	.word FLASH_IRQHandler          /* 20 */
	.word RCC_IRQHandler            /* 21 */
	.word EXTI0_IRQHandler          /* 22 */
	.word EXTI1_IRQHandler          /* 23 */
	.word EXTI2_IRQHandler          /* 24 */
	.word EXTI3_IRQHandler          /* 25 */
	.word EXTI4_IRQHandler          /* 26 */
	.word DMA1_Channel1_IRQHandler  /* 27 */
	.word DMA1_Channel2_IRQHandler  /* 28 */
	.word DMA1_Channel3_IRQHandler  /* 29 */
	.word DMA1_Channel4_IRQHandler  /* 30 */
	.word DMA1_Channel5_IRQHandler  /* 31 */
	.word DMA1_Channel6_IRQHandler  /* 32 */
	.word DMA1_Channel7_IRQHandler  /* 33 */
	.word ADC1_2_IRQHandler         /* 34 */
	.word USB_HP_CAN1_TX_IRQHandler /* 35 */
	.word USB_LP_CAN1_RX0_IRQHandler/* 36 */
	.word CAN1_RX1_IRQHandler       /* 37 */
	.word CAN1_SCE_IRQHandler       /* 38 */
	.word EXTI9_5_IRQHandler        /* 39 */
	.word TIM1_BRK_IRQHandler       /* 40 */
	.word TIM1_UP_IRQHandler        /* 41 */
	.word TIM1_TRG_COM_IRQHandler   /* 42 */
	.word TIM1_CC_IRQHandler        /* 43 */
	.word TIM2_IRQHandler           /* 44 */
	.word TIM3_IRQHandler           /* 45 */
	.word TIM4_IRQHandler           /* 46 */
	.word I2C1_EV_IRQHandler        /* 47 */
	.word I2C1_ER_IRQHandler        /* 48 */
	.word I2C2_EV_IRQHandler        /* 49 */
	.word I2C2_ER_IRQHandler        /* 50 */
	.word SPI1_IRQHandler           /* 51 */
	.word SPI2_IRQHandler           /* 52 */
	.word USART1_IRQHandler         /* 53 */
	.word USART2_IRQHandler         /* 54 */
	.word USART3_IRQHandler         /* 55 */
	.word EXTI15_10_IRQHandler      /* 56 */
	.word RTCAlarm_IRQHandler       /* 57 */
	.word USBWakeUp_IRQHandler      /* 58 */
	.word TIM8_BRK_IRQHandler       /* 59 */
	.word TIM8_UP_IRQHandler        /* 60 */
	.word TIM8_TRG_COM_IRQHandler   /* 61 */
	.word TIM8_CC_IRQHandler        /* 62 */
	.word RNG_IRQHandler            /* 63 */
	.word 0                         /* 64 */
	.word SDIO_IRQHandler           /* 65 */
	.word TIM5_IRQHandler           /* 66 */
	.word SPI3_IRQHandler           /* 67 */
	.word UART4_IRQHandler          /* 68 */
	.word UART5_IRQHandler          /* 69 */
	.word TIM6_IRQHandler           /* 70 */
	.word TIM7_IRQHandler           /* 71 */
	.word DMA2_Channel1_IRQHandler  /* 72 */
	.word DMA2_Channel2_IRQHandler  /* 73 */
	.word DMA2_Channel3_IRQHandler  /* 74 */
	.word DMA2_Channel4_IRQHandler  /* 75 */
	.word DMA2_Channel5_IRQHandler  /* 76 */
	.word ETH_IRQHandler            /* 77 */
	.word ETH_WKUP_IRQHandler       /* 78 */
	.word CAN2_TX_IRQHandler        /* 79 */
	.word CAN2_RX0_IRQHandler       /* 80 */
	.word CAN2_RX1_IRQHandler       /* 81 */
	.word CAN2_SCE_IRQHandler       /* 82 */
	.word USBFS_IRQHandler          /* 83 */
	.word USBHSWakeup_IRQHandler    /* 84 */
	.word USBHS_IRQHandler          /* 85 */
	.word DVP_IRQHandler            /* 86 */
	.word UART6_IRQHandler          /* 87 */
	.word UART7_IRQHandler          /* 88 */
	.word UART8_IRQHandler          /* 89 */
	.word TIM9_BRK_IRQHandler       /* 90 */
	.word TIM9_UP_IRQHandler        /* 91 */
	.word TIM9_TRG_COM_IRQHandler   /* 92 */
	.word TIM9_CC_IRQHandler        /* 93 */
	.word TIM10_BRK_IRQHandler      /* 94 */
	.word TIM10_UP_IRQHandler       /* 95 */
	.word TIM10_TRG_COM_IRQHandler  /* 96 */
	.word TIM10_CC_IRQHandler       /* 97 */
	.word DMA2_Channel6_IRQHandler  /* 98 */
	.word DMA2_Channel7_IRQHandler  /* 99 */
	.word DMA2_Channel8_IRQHandler  /* 100 */
	.word DMA2_Channel9_IRQHandler  /* 101 */
	.word DMA2_Channel10_IRQHandler /* 102 */
	.word DMA2_Channel11_IRQHandler /* 103 */
	.option pop

	.section .text.vector_handler, "ax", @progbits
	.weak NMI_Handler
	.weak HardFault_Handler
	.weak Ecall_M_Mode_Handler
	.weak Ecall_U_Mode_Handler
	.weak Break_Point_Handler
	.weak SysTick_Handler
	.weak SW_Handler
	.weak WWDG_IRQHandler
	.weak PVD_IRQHandler
	.weak TAMPER_IRQHandler
	.weak RTC_IRQHandler
	.weak FLASH_IRQHandler
	.weak RCC_IRQHandler
	.weak EXTI0_IRQHandler
	.weak EXTI1_IRQHandler
	.weak EXTI2_IRQHandler
	.weak EXTI3_IRQHandler
	.weak EXTI4_IRQHandler
	.weak DMA1_Channel1_IRQHandler
	.weak DMA1_Channel2_IRQHandler
	.weak DMA1_Channel3_IRQHandler
	.weak DMA1_Channel4_IRQHandler
	.weak DMA1_Channel5_IRQHandler
	.weak DMA1_Channel6_IRQHandler
	.weak DMA1_Channel7_IRQHandler
	.weak ADC1_2_IRQHandler
	.weak USB_HP_CAN1_TX_IRQHandler
	.weak USB_LP_CAN1_RX0_IRQHandler
	.weak CAN1_RX1_IRQHandler
	.weak CAN1_SCE_IRQHandler
	.weak EXTI9_5_IRQHandler
	.weak TIM1_BRK_IRQHandler
	.weak TIM1_UP_IRQHandler
	.weak TIM1_TRG_COM_IRQHandler
	.weak TIM1_CC_IRQHandler
	.weak TIM2_IRQHandler
	.weak TIM3_IRQHandler
	.weak TIM4_IRQHandler
	.weak I2C1_EV_IRQHandler
	.weak I2C1_ER_IRQHandler
	.weak I2C2_EV_IRQHandler
	.weak I2C2_ER_IRQHandler
	.weak SPI1_IRQHandler
	.weak SPI2_IRQHandler
	.weak USART1_IRQHandler
	.weak USART2_IRQHandler
	.weak USART3_IRQHandler
	.weak EXTI15_10_IRQHandler
	.weak RTCAlarm_IRQHandler
	.weak USBWakeUp_IRQHandler
	.weak TIM8_BRK_IRQHandler
	.weak TIM8_UP_IRQHandler
	.weak TIM8_TRG_COM_IRQHandler
	.weak TIM8_CC_IRQHandler
	.weak RNG_IRQHandler
	.weak SDIO_IRQHandler
	.weak TIM5_IRQHandler
	.weak SPI3_IRQHandler
	.weak UART4_IRQHandler
	.weak UART5_IRQHandler
	.weak TIM6_IRQHandler
	.weak TIM7_IRQHandler
	.weak DMA2_Channel1_IRQHandler
	.weak DMA2_Channel2_IRQHandler
	.weak DMA2_Channel3_IRQHandler
	.weak DMA2_Channel4_IRQHandler
	.weak DMA2_Channel5_IRQHandler
	.weak ETH_IRQHandler
	.weak ETH_WKUP_IRQHandler
	.weak CAN2_TX_IRQHandler
	.weak CAN2_RX0_IRQHandler
	.weak CAN2_RX1_IRQHandler
	.weak CAN2_SCE_IRQHandler
	.weak USBFS_IRQHandler
	.weak USBHSWakeup_IRQHandler
	.weak USBHS_IRQHandler
	.weak DVP_IRQHandler
	.weak UART6_IRQHandler
	.weak UART7_IRQHandler
	.weak UART8_IRQHandler
	.weak TIM9_BRK_IRQHandler
	.weak TIM9_UP_IRQHandler
	.weak TIM9_TRG_COM_IRQHandler
	.weak TIM9_CC_IRQHandler
	.weak TIM10_BRK_IRQHandler
	.weak TIM10_UP_IRQHandler
	.weak TIM10_TRG_COM_IRQHandler
	.weak TIM10_CC_IRQHandler
	.weak DMA2_Channel6_IRQHandler
	.weak DMA2_Channel7_IRQHandler
	.weak DMA2_Channel8_IRQHandler
	.weak DMA2_Channel9_IRQHandler
	.weak DMA2_Channel10_IRQHandler
	.weak DMA2_Channel11_IRQHandler

	.set NMI_Handler,                Default_Handler
	.set HardFault_Handler,          Default_Handler
	.set Ecall_M_Mode_Handler,       Default_Handler
	.set Ecall_U_Mode_Handler,       Default_Handler
	.set Break_Point_Handler,        Default_Handler
	.set SysTick_Handler,            Default_Handler
	.set SW_Handler,                 Default_Handler
	.set WWDG_IRQHandler,            Default_Handler
	.set PVD_IRQHandler,             Default_Handler
	.set TAMPER_IRQHandler,          Default_Handler
	.set RTC_IRQHandler,             Default_Handler
	.set FLASH_IRQHandler,           Default_Handler
	.set RCC_IRQHandler,             Default_Handler
	.set EXTI0_IRQHandler,           Default_Handler
	.set EXTI1_IRQHandler,           Default_Handler
	.set EXTI2_IRQHandler,           Default_Handler
	.set EXTI3_IRQHandler,           Default_Handler
	.set EXTI4_IRQHandler,           Default_Handler
	.set DMA1_Channel1_IRQHandler,   Default_Handler
	.set DMA1_Channel2_IRQHandler,   Default_Handler
	.set DMA1_Channel3_IRQHandler,   Default_Handler
	.set DMA1_Channel4_IRQHandler,   Default_Handler
	.set DMA1_Channel5_IRQHandler,   Default_Handler
	.set DMA1_Channel6_IRQHandler,   Default_Handler
	.set DMA1_Channel7_IRQHandler,   Default_Handler
	.set ADC1_2_IRQHandler,          Default_Handler
	.set USB_HP_CAN1_TX_IRQHandler,  Default_Handler
	.set USB_LP_CAN1_RX0_IRQHandler, Default_Handler
	.set CAN1_RX1_IRQHandler,        Default_Handler
	.set CAN1_SCE_IRQHandler,        Default_Handler
	.set EXTI9_5_IRQHandler,         Default_Handler
	.set TIM1_BRK_IRQHandler,        Default_Handler
	.set TIM1_UP_IRQHandler,         Default_Handler
	.set TIM1_TRG_COM_IRQHandler,    Default_Handler
	.set TIM1_CC_IRQHandler,         Default_Handler
	.set TIM2_IRQHandler,            Default_Handler
	.set TIM3_IRQHandler,            Default_Handler
	.set TIM4_IRQHandler,            Default_Handler
	.set I2C1_EV_IRQHandler,         Default_Handler
	.set I2C1_ER_IRQHandler,         Default_Handler
	.set I2C2_EV_IRQHandler,         Default_Handler
	.set I2C2_ER_IRQHandler,         Default_Handler
	.set SPI1_IRQHandler,            Default_Handler
	.set SPI2_IRQHandler,            Default_Handler
	.set USART1_IRQHandler,          Default_Handler
	.set USART2_IRQHandler,          Default_Handler
	.set USART3_IRQHandler,          Default_Handler
	.set EXTI15_10_IRQHandler,       Default_Handler
	.set RTCAlarm_IRQHandler,        Default_Handler
	.set USBWakeUp_IRQHandler,       Default_Handler
	.set TIM8_BRK_IRQHandler,        Default_Handler
	.set TIM8_UP_IRQHandler,         Default_Handler
	.set TIM8_TRG_COM_IRQHandler,    Default_Handler
	.set TIM8_CC_IRQHandler,         Default_Handler
	.set RNG_IRQHandler,             Default_Handler
	.set SDIO_IRQHandler,            Default_Handler
	.set TIM5_IRQHandler,            Default_Handler
	.set SPI3_IRQHandler,            Default_Handler
	.set UART4_IRQHandler,           Default_Handler
	.set UART5_IRQHandler,           Default_Handler
	.set TIM6_IRQHandler,            Default_Handler
	.set TIM7_IRQHandler,            Default_Handler
	.set DMA2_Channel1_IRQHandler,   Default_Handler
	.set DMA2_Channel2_IRQHandler,   Default_Handler
	.set DMA2_Channel3_IRQHandler,   Default_Handler
	.set DMA2_Channel4_IRQHandler,   Default_Handler
	.set DMA2_Channel5_IRQHandler,   Default_Handler
	.set ETH_IRQHandler,             Default_Handler
	.set ETH_WKUP_IRQHandler,        Default_Handler
	.set CAN2_TX_IRQHandler,         Default_Handler
	.set CAN2_RX0_IRQHandler,        Default_Handler
	.set CAN2_RX1_IRQHandler,        Default_Handler
	.set CAN2_SCE_IRQHandler,        Default_Handler
	.set USBFS_IRQHandler,           Default_Handler
	.set USBHSWakeup_IRQHandler,     Default_Handler
	.set USBHS_IRQHandler,           Default_Handler
	.set DVP_IRQHandler,             Default_Handler
	.set UART6_IRQHandler,           Default_Handler
	.set UART7_IRQHandler,           Default_Handler
	.set UART8_IRQHandler,           Default_Handler
	.set TIM9_BRK_IRQHandler,        Default_Handler
	.set TIM9_UP_IRQHandler,         Default_Handler
	.set TIM9_TRG_COM_IRQHandler,    Default_Handler
	.set TIM9_CC_IRQHandler,         Default_Handler
	.set TIM10_BRK_IRQHandler,       Default_Handler
	.set TIM10_UP_IRQHandler,        Default_Handler
	.set TIM10_TRG_COM_IRQHandler,   Default_Handler
	.set TIM10_CC_IRQHandler,        Default_Handler
	.set DMA2_Channel6_IRQHandler,   Default_Handler
	.set DMA2_Channel7_IRQHandler,   Default_Handler
	.set DMA2_Channel8_IRQHandler,   Default_Handler
	.set DMA2_Channel9_IRQHandler,   Default_Handler
	.set DMA2_Channel10_IRQHandler,  Default_Handler
	.set DMA2_Channel11_IRQHandler,  Default_Handler

Default_Handler:
1:
	j	1b

	.section .text.handle_reset, "ax", @progbits
	.global handle_reset
	.align 2
handle_reset:
	.option push
	.option norelax
	la	gp, __global_pointer$
	.option pop
	la	sp, _eusrstack

	/* Copy .data from Flash to SRAM */
	la	a0, _data_lma
	la	a1, _data_vma
	la	a2, _edata
	bgeu	a1, a2, 2f
1:
	lw	t0, 0(a0)
	sw	t0, 0(a1)
	addi	a0, a0, 4
	addi	a1, a1, 4
	bltu	a1, a2, 1b
2:

	/* Zero .bss */
	la	a0, _sbss
	la	a1, _ebss
	bgeu	a0, a1, 4f
3:
	sw	zero, 0(a0)
	addi	a0, a0, 4
	bltu	a0, a1, 3b
4:

	/* Enable QingKe pipelining and instruction prediction (CORE_CFGR 0xbc0) */
	li	t0, 0x1f
	csrw	0xbc0, t0

	/* Disable HPE and interrupt nesting (INTSYSCR 0x804 = 0) for standard GCC ISRs */
	csrw	0x804, zero

	/* Machine mode, interrupts globally disabled until board_init completes */
	li	t0, 0x1800
	csrw	mstatus, t0

	/* Set PFIC vectored table mode: BASEADDR = _vector_base, MODE = 3 */
	la	t0, _vector_base
	ori	t0, t0, 3
	csrw	mtvec, t0

	call	main
5:
	j	5b
