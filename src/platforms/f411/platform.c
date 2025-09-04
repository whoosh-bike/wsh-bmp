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

#include "general.h"
#include "platform.h"
#include "usb.h"
#include "aux_serial.h"
#include "morse.h"

#include <libopencm3/cm3/scb.h>
#include <libopencm3/cm3/nvic.h>
#include <libopencm3/stm32/exti.h>
#include <libopencm3/stm32/usart.h>
#include <libopencm3/stm32/syscfg.h>
#include <libopencm3/usb/usbd.h>
#include <libopencm3/cm3/systick.h>
#include <libopencm3/cm3/cortex.h>
#include <libopencm3/stm32/adc.h>
#include <libopencm3/stm32/flash.h>

#include <libopencm3/usb/dwc/otg_fs.h>

#define LIBOPENCM3_ADC_H
#define NO_USB_VBUSS			1

#ifdef ENABLE_DEBUG
#define PLATFORM_HAS_DEBUG
// bool debug_bmp = true;
//monitor debug enable
#endif

jmp_buf fatal_error_jmpbuf;
extern char _ebss[];

uint32_t __attribute__(( section(".bootmagic") )) bootmagic[4];

const struct rcc_clock_scale f411_rcc_hse_24mhz_3v3 = {
	/* 84MHz */
	.pllm = 24,
	.plln = 336,
	.pllp = 4,
	.pllq = 7,
	.pllr = 0,
	.pll_source = RCC_CFGR_PLLSRC_HSE_CLK,
	.hpre = RCC_CFGR_HPRE_NODIV,
	.ppre1 = RCC_CFGR_PPRE_DIV2,
	.ppre2 = RCC_CFGR_PPRE_NODIV,
	.voltage_scale = PWR_SCALE1,
	.flash_config = FLASH_ACR_DCEN | FLASH_ACR_ICEN |
			FLASH_ACR_LATENCY_2WS,
	.ahb_frequency  = 84000000,
	.apb1_frequency = 42000000,
	.apb2_frequency = 84000000,
};

bool button_is_pressed(void)
{
	return !gpio_get(BUTTON_PORT, BUTTON_PIN);
}

static void adc_init(void);

static void sleep_cnt(void)
{
	volatile uint32_t wake = 15000000;
	while (wake-- > 0) {};
}

static uint8_t platform_led_test_flag = 0;
uint8_t platform_if_led_test(void)
{
	return platform_led_test_flag;
}

void platform_led_test(void)
{
	platform_led_test_flag = 1;
	gpio_set(LED_PORT, LED_BOOTLOADER);
	gpio_set(LED_PORT, LED_ERROR);
	gpio_set(LED_PORT, LED_IDLE_RUN);
	for(uint16_t i = 0; i < 5; i++)
	{
		gpio_set(LED_PORT, LED_BOOTLOADER);
		gpio_clear(LED_PORT, LED_IDLE_RUN);
		sleep_cnt();

		gpio_set(LED_PORT, LED_IDLE_RUN);
		gpio_clear(LED_PORT, LED_ERROR);
		sleep_cnt();

		gpio_set(LED_PORT, LED_ERROR);
		gpio_clear(LED_PORT, LED_BOOTLOADER);
		sleep_cnt();
	}
	gpio_set(LED_PORT, LED_BOOTLOADER);
	gpio_set(LED_PORT, LED_ERROR);
	gpio_set(LED_PORT, LED_IDLE_RUN);
	platform_led_test_flag = 0;
}

void reset_to_boot_stm(void)
{
	bootmagic[2] = BOOTMAGIC2;
	bootmagic[3] = BOOTMAGIC3;
	blackmagic_usb_deinit();
	scb_reset_system();
	scb_reset_core();
}

void reset_to_stm32_boot_from_tag_or_button(void)
{
	/* Assert blue LED as indicator we are in the bootloader */
	gpio_mode_setup(LED_PORT, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, LED_BOOTLOADER);
	gpio_clear(LED_PORT, LED_BOOTLOADER);

	/* Jump to the built in bootloader by mapping System flash.
		   As we just come out of reset, no other deinit is needed!*/
	rcc_periph_clock_enable(RCC_SYSCFG);
	SYSCFG_MEMRM &= ~3;
	SYSCFG_MEMRM |= 1;
	// scb_reset_system();
	scb_reset_core();
}

void reset_to_boot_bmp(void)
{
	blackmagic_usb_deinit();
	/* Assert blue LED as indicator we are in the bootloader */
	gpio_mode_setup(LED_PORT, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, LED_BOOTLOADER);
	gpio_clear(LED_PORT, LED_BOOTLOADER);

	bootmagic[0] = BOOTMAGIC0;
	bootmagic[1] = BOOTMAGIC1;
	scb_reset_system();
	scb_reset_core();
}

void platform_reboot(void)
{
	gpio_mode_setup(LED_PORT, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, LED_ERROR);
	gpio_clear(LED_PORT, LED_ERROR);
	blackmagic_usb_deinit();
	scb_reset_system();
	scb_reset_core();
}

void platform_init(void)
{
	// volatile uint32_t *magic = (uint32_t *)_ebss;

	rcc_periph_clock_enable(RCC_GPIOA);
	// rcc_periph_clock_enable(RCC_GPIOC);
	rcc_periph_clock_enable(RCC_GPIOB);

	if (button_is_pressed() ||
		((bootmagic[2] == BOOTMAGIC2) && (bootmagic[3] == BOOTMAGIC3)))
	{
		bootmagic[2] = 0;
		bootmagic[3] = 0;

		reset_to_stm32_boot_from_tag_or_button();
	}

	rcc_clock_setup_pll(&f411_rcc_hse_24mhz_3v3);

	rcc_periph_clock_enable(RCC_OTGFS);
	rcc_periph_clock_enable(RCC_CRC);

	gpio_mode_setup(GPIOA, GPIO_MODE_AF, GPIO_PUPD_NONE, GPIO11 | GPIO12);
	gpio_set_af(GPIOA, GPIO_AF10, GPIO11 | GPIO12);
	// gpio_mode_setup(GPIOA, GPIO_MODE_AF, GPIO_PUPD_NONE, GPIO9 | GPIO11 | GPIO12);
	// gpio_set_af(GPIOA, GPIO_AF10, GPIO9 | GPIO11 | GPIO12);

	// GPIOA_OSPEEDR &= 0x0000C000;
	// GPIOA_OSPEEDR |= 0x00008000;

	// GPIOB_OSPEEDR &= 0x00000033;
	// GPIOB_OSPEEDR |= 0x00000022;

	gpio_mode_setup(TDI_PORT, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, TDI_PIN);
	gpio_set_output_options(TDI_PORT, GPIO_OTYPE_PP, GPIO_OSPEED_2MHZ, TDI_PIN);

	gpio_mode_setup(TDO_PORT, GPIO_MODE_INPUT, GPIO_PUPD_NONE, TDO_PIN);
	gpio_set_output_options(TDO_PORT, GPIO_OTYPE_PP, GPIO_OSPEED_2MHZ, TDO_PIN);

	/*gpio_set_mode(TMS_PORT, GPIO_MODE_OUTPUT_2_MHZ,
	              GPIO_CNF_INPUT_FLOAT, TMS_PIN);
	gpio_set_mode(TCK_PORT, GPIO_MODE_OUTPUT_2_MHZ,
	              GPIO_CNF_OUTPUT_PUSHPULL, TCK_PIN);*/

	gpio_mode_setup(TMS_PORT, GPIO_MODE_INPUT, GPIO_PUPD_NONE, TMS_PIN);
	gpio_set_output_options(TMS_PORT, GPIO_OTYPE_PP, GPIO_OSPEED_2MHZ, TMS_PIN);

	gpio_mode_setup(TCK_PORT, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, TCK_PIN);
	gpio_set_output_options(TCK_PORT, GPIO_OTYPE_PP, GPIO_OSPEED_2MHZ, TCK_PIN);

	gpio_mode_setup(LED_PORT, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, LED_IDLE_RUN | LED_ERROR | LED_BOOTLOADER);
	gpio_mode_setup(LED_PORT_UART, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, LED_UART);
	gpio_set_output_options(LED_PORT_UART, GPIO_OTYPE_PP, GPIO_OSPEED_2MHZ, LED_UART);
	gpio_set(LED_PORT, LED_BOOTLOADER);

	gpio_set(PWR_BR_PORT, PWR_BR_PIN);
	gpio_mode_setup(PWR_BR_PORT, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, PWR_BR_PIN);
	gpio_set_output_options(PWR_BR_PORT, GPIO_OTYPE_PP, GPIO_OSPEED_2MHZ, PWR_BR_PIN);

#ifdef PLATFORM_HAS_POWER_SWITCH
	gpio_set(PWR_BR_PORT, PWR_BR_PIN);
	gpio_mode_setup(PWR_BR_PORT, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, PWR_BR_PIN);
	gpio_set_output_options(PWR_BR_PORT, GPIO_OTYPE_PP, GPIO_OSPEED_2MHZ, PWR_BR_PIN);
#endif

	adc_init();

	platform_timing_init();
	aux_serial_init();
	blackmagic_usb_init();
#if NO_USB_VBUSS
	// https://github.com/libopencm3/libopencm3/pull/1256#issuecomment-779424001
	OTG_FS_GCCFG |= OTG_GCCFG_NOVBUSSENS | OTG_GCCFG_PWRDWN;
	OTG_FS_GCCFG &= ~(OTG_GCCFG_VBUSBSEN | OTG_GCCFG_VBUSASEN);
#endif
}

void platform_nrst_set_val(bool assert) { (void)assert; }
bool platform_nrst_get_val(void) { return false; }

static void adc_init(void)
{
	rcc_periph_clock_enable(RCC_ADC1);
	
	gpio_mode_setup(GPIOA, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, GPIO4);

	adc_power_off(ADC1);
	adc_disable_scan_mode(ADC1);
	adc_set_single_conversion_mode(ADC1);
	adc_disable_external_trigger_regular(ADC1);
	adc_set_right_aligned(ADC1);
	adc_set_sample_time_on_all_channels(ADC1, 0x3);
        adc_enable_temperature_sensor();
	adc_power_on(ADC1);

	/* Wait for ADC starting up. */
	for (int i = 0; i < 800000; i++)    /* Wait a bit. */
		__asm__("nop");

	// adc_reset_calibration(ADC1);
	// adc_calibration(ADC1);
}

int platform_hwversion(void)
{
	return 0;
}

uint32_t platform_target_voltage_sense(void)
{
	/*
	 * Returns the voltage in tenths of a volt (so 33 means 3.3V),
	 * except for hardware version 1.
	 * This function is only needed for implementations that allow the
	 * target to be powered from the debug probe
	 */

	const uint8_t channel = 4;
	adc_set_regular_sequence(ADC1, 1, (uint8_t*)&channel);
	adc_start_conversion_regular(ADC1);
	/* Wait for end of conversion. */
	while (!adc_eoc(ADC1));
	uint32_t platform_adc_value = adc_read_regular(ADC1);

	const uint8_t ref_channel = 17;
	adc_set_regular_sequence(ADC1, 1, (uint8_t*)&ref_channel);
	adc_start_conversion_regular(ADC1);
	/* Wait for end of conversion. */
	while (!adc_eoc(ADC1));
	uint32_t vrefint_value = adc_read_regular(ADC1);

	/* Value in mV*/
	uint32_t val = (platform_adc_value * 2400) / vrefint_value;

	return (val / 100U);
}

const char *platform_target_voltage(void)
{
	static char ret[] = "0.00V";
	const uint8_t channel = 4;

	adc_set_regular_sequence(ADC1, 1, (uint8_t*)&channel);
	adc_start_conversion_regular(ADC1);
	/* Wait for end of conversion. */
	while (!adc_eoc(ADC1));
	uint32_t platform_adc_value = adc_read_regular(ADC1);

	const uint8_t ref_channel = 17;
	adc_set_regular_sequence(ADC1, 1, (uint8_t*)&ref_channel);
	adc_start_conversion_regular(ADC1);
	/* Wait for end of conversion. */
	while (!adc_eoc(ADC1));
	uint32_t vrefint_value = adc_read_regular(ADC1);

	/* Value in mV*/
	uint32_t val = (platform_adc_value * 2400) / vrefint_value;
	ret[0] = '0' +	val / 1000;
	ret[2] = '0' + (val /  100) % 10;
	ret[3] = '0' + (val /	10) % 10;

	return ret;
}

void platform_request_boot(void)
{
	uint32_t *magic = (uint32_t *)&_ebss;
	magic[0] = BOOTMAGIC0;
	magic[1] = BOOTMAGIC1;
	scb_reset_system();
}

#ifdef PLATFORM_HAS_POWER_SWITCH
bool platform_target_get_power(void)
{
	return !gpio_get(PWR_BR_PORT, PWR_BR_PIN);
}

bool platform_target_set_power(bool power)
{
	if(power)
		gpio_mode_setup(PWR_BR_PORT, GPIO_MODE_INPUT, GPIO_PUPD_PULLDOWN, PWR_BR_PIN);
	else
		gpio_mode_setup(PWR_BR_PORT, GPIO_MODE_INPUT, GPIO_PUPD_PULLUP, PWR_BR_PIN);

	// gpio_set_val(PWR_BR_PORT, PWR_BR_PIN, !power);
	return true;
}
#endif

void platform_target_clk_output_enable(bool enable)
{
	(void)enable;
}

bool platform_spi_init(const spi_bus_e bus)
{
	(void)bus;
	return false;
}

bool platform_spi_deinit(const spi_bus_e bus)
{
	(void)bus;
	return false;
}

bool platform_spi_chip_select(const uint8_t device_select)
{
	(void)device_select;
	return false;
}

uint8_t platform_spi_xfer(const spi_bus_e bus, const uint8_t value)
{
	(void)bus;
	return value;
}

// make PROBE_HOST=f411 TARGETS=stm32/f4 BMP_BOOTLOADER=1 OPT_FLAGS=-O0
// make PROBE_HOST=f411 TARGETS=stm32/f4 BMP_BOOTLOADER=1
// make clean NO_LIBOPENCM3=NO_LIBOPENCM3
// MI_00 - COM24; MI_02 - COM23
