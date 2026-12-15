/* Copyright 2015 STMicroelectronics.
 * Vector layout adapted from the bundled MDK-ARM startup.
 *
 * Redistribution and use in source and binary forms, with or without modification,
 * are permitted provided that the following conditions are met:
 *   1. Redistributions of source code must retain the above copyright notice,
 *      this list of conditions and the following disclaimer.
 *   2. Redistributions in binary form must reproduce the above copyright notice,
 *      this list of conditions and the following disclaimer in the documentation
 *      and/or other materials provided with the distribution.
 *   3. Neither the name of STMicroelectronics nor the names of its contributors
 *      may be used to endorse or promote products derived from this software
 *      without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
 * CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

 *******************************************************************************

 */

.syntax unified
.cpu cortex-m4
.fpu fpv4-sp-d16
.thumb

.section .text.Reset_Handler,"ax",%progbits
.global Reset_Handler
.type Reset_Handler,%function
.thumb_func
Reset_Handler:
    bl SystemInit

    /* Copy initialized data and clear only the zero-initialized RAM. */
    ldr r0, =__data_load
    ldr r1, =__data_start
    ldr r2, =__data_end
1:  cmp r1, r2
    bhs 2f
    ldr r3, [r0], #4
    str r3, [r1], #4
    b 1b

2:  ldr r1, =__bss_start
    ldr r2, =__bss_end
    movs r3, #0
3:  cmp r1, r2
    bhs 4f
    str r3, [r1], #4
    b 3b

4:  bl __libc_init_array
    bl main
    b Default_Handler
.size Reset_Handler, . - Reset_Handler

.section .text.Default_Handler,"ax",%progbits
.type Default_Handler,%function
.thumb_func
Default_Handler:
    b .
.size Default_Handler, . - Default_Handler

/* With -nostartfiles, no legacy .init fragments are present. */
.section .text._init,"ax",%progbits
.global _init
.type _init,%function
.thumb_func
_init:
    bx lr
.size _init, . - _init

.macro irq name
    .weak \name
    .thumb_set \name, Default_Handler
    .word \name
.endm

.section .isr_vector,"a",%progbits
.balign 512
.global g_pfnVectors
.type g_pfnVectors,%object
g_pfnVectors:
    .word __stack_top
    .word Reset_Handler
    irq NMI_Handler
    irq HardFault_Handler
    irq MemManage_Handler
    irq BusFault_Handler
    irq UsageFault_Handler
    .word 0
    .word 0
    .word 0
    .word 0
    irq SVC_Handler
    irq DebugMon_Handler
    .word 0
    irq PendSV_Handler
    irq SysTick_Handler
    irq WWDG_IRQHandler
    irq PVD_IRQHandler
    irq TAMP_STAMP_IRQHandler
    irq RTC_WKUP_IRQHandler
    irq FLASH_IRQHandler
    irq RCC_IRQHandler
    irq EXTI0_IRQHandler
    irq EXTI1_IRQHandler
    irq EXTI2_IRQHandler
    irq EXTI3_IRQHandler
    irq EXTI4_IRQHandler
    irq DMA1_Stream0_IRQHandler
    irq DMA1_Stream1_IRQHandler
    irq DMA1_Stream2_IRQHandler
    irq DMA1_Stream3_IRQHandler
    irq DMA1_Stream4_IRQHandler
    irq DMA1_Stream5_IRQHandler
    irq DMA1_Stream6_IRQHandler
    irq ADC_IRQHandler
    irq CAN1_TX_IRQHandler
    irq CAN1_RX0_IRQHandler
    irq CAN1_RX1_IRQHandler
    irq CAN1_SCE_IRQHandler
    irq EXTI9_5_IRQHandler
    irq TIM1_BRK_TIM9_IRQHandler
    irq TIM1_UP_TIM10_IRQHandler
    irq TIM1_TRG_COM_TIM11_IRQHandler
    irq TIM1_CC_IRQHandler
    irq TIM2_IRQHandler
    irq TIM3_IRQHandler
    irq TIM4_IRQHandler
    irq I2C1_EV_IRQHandler
    irq I2C1_ER_IRQHandler
    irq I2C2_EV_IRQHandler
    irq I2C2_ER_IRQHandler
    irq SPI1_IRQHandler
    irq SPI2_IRQHandler
    irq USART1_IRQHandler
    irq USART2_IRQHandler
    irq USART3_IRQHandler
    irq EXTI15_10_IRQHandler
    irq RTC_Alarm_IRQHandler
    irq OTG_FS_WKUP_IRQHandler
    irq TIM8_BRK_TIM12_IRQHandler
    irq TIM8_UP_TIM13_IRQHandler
    irq TIM8_TRG_COM_TIM14_IRQHandler
    irq TIM8_CC_IRQHandler
    irq DMA1_Stream7_IRQHandler
    irq FSMC_IRQHandler
    irq SDIO_IRQHandler
    irq TIM5_IRQHandler
    irq SPI3_IRQHandler
    irq UART4_IRQHandler
    irq UART5_IRQHandler
    irq TIM6_DAC_IRQHandler
    irq TIM7_IRQHandler
    irq DMA2_Stream0_IRQHandler
    irq DMA2_Stream1_IRQHandler
    irq DMA2_Stream2_IRQHandler
    irq DMA2_Stream3_IRQHandler
    irq DMA2_Stream4_IRQHandler
    .word 0
    .word 0
    irq CAN2_TX_IRQHandler
    irq CAN2_RX0_IRQHandler
    irq CAN2_RX1_IRQHandler
    irq CAN2_SCE_IRQHandler
    irq OTG_FS_IRQHandler
    irq DMA2_Stream5_IRQHandler
    irq DMA2_Stream6_IRQHandler
    irq DMA2_Stream7_IRQHandler
    irq USART6_IRQHandler
    irq I2C3_EV_IRQHandler
    irq I2C3_ER_IRQHandler
    irq OTG_HS_EP1_OUT_IRQHandler
    irq OTG_HS_EP1_IN_IRQHandler
    irq OTG_HS_WKUP_IRQHandler
    irq OTG_HS_IRQHandler
    .word 0
    .word 0
    irq HASH_RNG_IRQHandler
    irq FPU_IRQHandler
.size g_pfnVectors, . - g_pfnVectors

.section .note.GNU-stack,"",%progbits
