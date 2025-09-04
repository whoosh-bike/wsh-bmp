/*
 * This file is part of the Black Magic Debug project.
 *
 * Copyright (C) 2011  Black Sphere Technologies Ltd.
 * Written by Gareth McMullin <gareth@blacksphere.co.nz>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

/* This file implements the platform specific functions for the STM32
 * implementation.
 */
#ifndef PLATFORMS_F411_PLATFORM_H
#define PLATFORMS_F411_PLATFORM_H

#include "gpio.h"
#include "timing.h"
#include "timing_stm32.h"

#include <setjmp.h>

#include <libopencm3/stm32/rcc.h>

#define LOC_VERSION				"2.2"

#ifdef WITH_BOOT
#define PLATFORM_LOC_VERSION	LOC_VERSION " boot"
#else
#define PLATFORM_LOC_VERSION	LOC_VERSION " no_boot"
#endif

#ifdef ENABLE_DEBUG
#define PLATFORM_HAS_DEBUG
extern bool debug_bmp;
#endif

// #define PLATFORM_HAS_TRACESWO
#define PLATFORM_HAS_POWER_SWITCH

#define PLATFORM_IDENT "(stm32f411) "
/* Important pin mappings for STM32 implementation:
		* JTAG/SWD
				* PA1: TDI<br>
				* PB14: TMS/SWDIO<br>
				* PA5: TCK/SWCLK<br>
				* PB3: TDO/TRACESWO<br>
				* PB5: TRST<br>
				* PB4: SRST<br>
		* USB USART
				* PB6: USART1 TX
				* PB7: USART1 RX
		* +3V3
				* PB8 - turn on IRLML5103 transistor
		* Force DFU mode button: PA0
 */

/* Hardware definitions... */
#define TDI_PORT				GPIOB
#define TMS_PORT				GPIOB
#define TCK_PORT				GPIOA
#define TDO_PORT				GPIOB
#define TDI_PIN					GPIO2
#define TMS_PIN					GPIO0
#define TCK_PIN					GPIO7
#define TDO_PIN					GPIO1

#define SWDIO_PORT				TMS_PORT
#define SWCLK_PORT				TCK_PORT
#define SWDIO_PIN				TMS_PIN
#define SWCLK_PIN				TCK_PIN

#define TRST_PORT				GPIOB
#define TRST_PIN				GPIO10
#define SRST_PORT				GPIOB
#define SRST_PIN				GPIO4

#define PWR_BR_PORT				GPIOA
#define PWR_BR_PIN				GPIO5

#define LED_PORT				GPIOB
#define LED_PORT_UART			GPIOB
#define LED_UART				GPIO8
#define LED_IDLE_RUN			GPIO13	//Led Green
#define LED_ERROR				GPIO12	//Led Red
#define LED_BOOTLOADER			GPIO14	//Led Blue

#define USBUSART				USART1
#define USBUSART_CR1			USART1_CR1
#define USBUSART_DR				USART1_DR
#define USBUSART_IRQ			NVIC_USART1_IRQ
#define USBUSART_CLK			RCC_USART1
#define USBUSART_TX_PORT		GPIOA
#define USBUSART_RX_PORT		GPIOB
#define USBUSART_TX_PIN			GPIO15
#define USBUSART_RX_PIN			GPIO3
#define USBUSART_ISR(x)			usart1_isr(x)
#define USBUSART_DMA_BUS		DMA2
#define USBUSART_DMA_CLK		RCC_DMA2
#define USBUSART_DMA_TX_CHAN	DMA_STREAM7
#define USBUSART_DMA_TX_IRQ		NVIC_DMA2_STREAM7_IRQ
#define USBUSART_DMA_TX_ISR(x)	dma2_stream7_isr(x)
#define USBUSART_DMA_RX_CHAN	DMA_STREAM5
#define USBUSART_DMA_RX_IRQ		NVIC_DMA2_STREAM5_IRQ
#define USBUSART_DMA_RX_ISR(x)	dma2_stream5_isr(x)

/*
#define USBUSART				USART2
#define USBUSART_CR1			USART2_CR1
#define USBUSART_DR				USART2_DR
#define USBUSART_IRQ			NVIC_USART2_IRQ
#define USBUSART_CLK			RCC_USART2
#define USBUSART_PORT			GPIOA
#define USBUSART_TX_PIN			GPIO1
#define USBUSART_RX_PIN			GPIO0
#define USBUSART_ISR(x)			usart2_isr(x)
#define USBUSART_DMA_BUS		DMA1
#define USBUSART_DMA_CLK		RCC_DMA1
#define USBUSART_DMA_TX_CHAN	DMA_STREAM6
#define USBUSART_DMA_TX_IRQ		NVIC_DMA1_STREAM6_IRQ
#define USBUSART_DMA_TX_ISR(x)	dma1_stream6_isr(x)
#define USBUSART_DMA_RX_CHAN	DMA_STREAM5
#define USBUSART_DMA_RX_IRQ		NVIC_DMA1_STREAM5_IRQ
#define USBUSART_DMA_RX_ISR(x)	dma1_stream5_isr(x)
*/
/* For STM32F4 DMA trigger source must be specified */
#define USBUSART_DMA_TRG		DMA_SxCR_CHSEL_4

#define BOOTMAGIC0 0xb007da7a
#define BOOTMAGIC1 0xbaadfeed
#define BOOTMAGIC2 0xb7e8af48
#define BOOTMAGIC3 0xfeeddead

#define SWO_PORT GPIOC
#define SWO_PIN  GPIO6

/*
 * Interrupt priorities. Low numbers are high priority.
 * TIM3 is used for traceswo capture and must be highest priority.
 */
#define IRQ_PRI_USB          (1U << 4U)
#define IRQ_PRI_USBUSART     (2U << 4U)
#define IRQ_PRI_USBUSART_DMA (2U << 4U)
#define IRQ_PRI_SWO_TIM      (0U << 4U)

/* Use TIM3 Input 1 (from PC6/TDO) */
#define SWO_TIM             TIM3
#define SWO_TIM_CLK_EN()    rcc_periph_clock_enable(RCC_TIM3)
#define SWO_TIM_IRQ         NVIC_TIM3_IRQ
#define SWO_TIM_ISR(x)      tim3_isr(x)
#define SWO_IC_IN           TIM_IC_IN_TI1
#define SWO_IC_RISING       TIM_IC1
#define SWO_CC_RISING       TIM3_CCR1
#define SWO_ITR_RISING      TIM_DIER_CC1IE
#define SWO_STATUS_RISING   TIM_SR_CC1IF
#define SWO_IC_FALLING      TIM_IC2
#define SWO_CC_FALLING      TIM3_CCR2
#define SWO_STATUS_FALLING  TIM_SR_CC2IF
#define SWO_STATUS_OVERFLOW (TIM_SR_CC1OF | TIM_SR_CC2OF)
#define SWO_TRIG_IN         TIM_SMCR_TS_TI1FP1
#define SWO_TIM_PIN_AF      GPIO_AF2

extern uint32_t __attribute__(( section(".bootmagic") )) magic_buf[];

#define TMS_SET_MODE() \
	gpio_mode_setup(TMS_PORT, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, TMS_PIN);

#define SWDIO_MODE_FLOAT() \
	gpio_mode_setup(SWDIO_PORT, GPIO_MODE_INPUT, GPIO_PUPD_NONE, SWDIO_PIN);

#define SWDIO_MODE_DRIVE() \
	gpio_mode_setup(SWDIO_PORT, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, SWDIO_PIN);

#define UART_PIN_SETUP() do { \
        gpio_mode_setup(USBUSART_TX_PORT, GPIO_MODE_AF, GPIO_PUPD_NONE, USBUSART_TX_PIN); \
        gpio_set_output_options(USBUSART_TX_PORT, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, USBUSART_TX_PIN); \
        gpio_set_af(USBUSART_TX_PORT, GPIO_AF7, USBUSART_TX_PIN); \
        gpio_mode_setup(USBUSART_RX_PORT, GPIO_MODE_AF, GPIO_PUPD_PULLUP, USBUSART_RX_PIN); \
        gpio_set_output_options(USBUSART_RX_PORT, GPIO_OTYPE_OD, GPIO_OSPEED_50MHZ, USBUSART_RX_PIN); \
        gpio_set_af(USBUSART_RX_PORT, GPIO_AF7, USBUSART_RX_PIN); \
} while(0)

// extern const struct rcc_clock_scale f411_rcc_hse_24mhz_3v3;

#define BUTTON_PORT				GPIOA
#define BUTTON_PIN				GPIO10

bool button_is_pressed(void);
void reset_to_boot_stm(void);
void reset_to_boot_bmp(void);
void platform_led_test(void);
uint8_t platform_if_led_test(void);
void platform_reboot(void);

#define USB_DRIVER		stm32f107_usb_driver
#define USB_IRQ			NVIC_OTG_FS_IRQ
#define USB_ISR(x)		otg_fs_isr(x)

#define TRACE_TIM TIM3
#define TRACE_TIM_CLK_EN()				rcc_periph_clock_enable(RCC_TIM3)
#define TRACE_IRQ						NVIC_TIM3_IRQ
#define TRACE_ISR(x)					tim3_isr(x)

#define gpio_set_val(port, pin, val) do {	\
	if(val)					\
		gpio_set((port), (pin));	\
	else					\
		gpio_clear((port), (pin));	\
} while(0)

#define SET_RUN_STATE(state)	{running_status = (state);}
#define SET_IDLE_STATE(state)	{gpio_set_val(LED_PORT, LED_IDLE_RUN, !state);}
#define SET_ERROR_STATE(state)	{gpio_set_val(LED_PORT, LED_ERROR, !state);}

/*
 * Use newlib provided integer only stdio functions
 */

/* sscanf */
#ifdef sscanf
#undef sscanf
#define sscanf siscanf
#else
#define sscanf siscanf
#endif
/* sprintf */
#ifdef sprintf
#undef sprintf
#define sprintf siprintf
#else
#define sprintf siprintf
#endif
/* vasprintf */
#ifdef vasprintf
#undef vasprintf
#define vasprintf vasiprintf
#else
#define vasprintf vasiprintf
#endif
/* snprintf */
#ifdef snprintf
#undef snprintf
#define snprintf sniprintf
#else
#define snprintf sniprintf
#endif

#endif /* PLATFORMS_F411_PLATFORM_H */
