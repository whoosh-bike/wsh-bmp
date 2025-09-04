/*
 * This file is part of the Black Magic Debug project.
 *
 * Copyright (C) 2013 Gareth McMullin <gareth@blacksphere.co.nz>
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

#include <string.h>
#include <libopencm3/cm3/systick.h>
#include <libopencm3/stm32/rcc.h>
#include <libopencm3/stm32/gpio.h>
#include <libopencm3/cm3/scb.h>

#include "usbdfu.h"
#include "general.h"
#include "platform.h"
#include <libopencm3/usb/dwc/otg_fs.h>

#define NO_USB_VBUSS			1

uintptr_t app_address = 0x08004000;
// extern char _ebss[];

uint32_t __attribute__(( section(".bootmagic") )) bootmagic[4];

#include <libopencm3/stm32/flash.h>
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

void dfu_detach(void)
{
	scb_reset_system();
}

int main(void)
{
	// volatile uint32_t *magic = (uint32_t *)_ebss;
	rcc_periph_clock_enable(RCC_GPIOA);

	if (button_is_pressed() ||
	   ((bootmagic[0] == BOOTMAGIC0) && (bootmagic[1] == BOOTMAGIC1))) {
		bootmagic[0] = 0;
		bootmagic[1] = 0;
	} else {
		dfu_jump_app_if_valid();
	}
	rcc_clock_setup_pll(&f411_rcc_hse_24mhz_3v3);

	/* Assert blue LED as indicator we are in the bootloader */
	rcc_periph_clock_enable(RCC_GPIOB);
	gpio_mode_setup(LED_PORT, GPIO_MODE_OUTPUT,
					GPIO_PUPD_NONE, LED_BOOTLOADER);
	gpio_set_output_options(LED_PORT, GPIO_OTYPE_PP, GPIO_OSPEED_2MHZ, LED_BOOTLOADER);
	gpio_clear(LED_PORT, LED_BOOTLOADER);

	/* Enable peripherals */
	rcc_periph_clock_enable(RCC_OTGFS);

	/* Set up USB Pins and alternate function*/
	gpio_mode_setup(GPIOA, GPIO_MODE_AF, GPIO_PUPD_NONE, GPIO11 | GPIO12);
	gpio_set_af(GPIOA, GPIO_AF10, GPIO11 | GPIO12);

 	dfu_protect(false);
	dfu_init(&USB_DRIVER);
#if NO_USB_VBUSS
	// https://github.com/libopencm3/libopencm3/pull/1256#issuecomment-779424001
	OTG_FS_GCCFG |= OTG_GCCFG_NOVBUSSENS | OTG_GCCFG_PWRDWN;
	OTG_FS_GCCFG &= ~(OTG_GCCFG_VBUSBSEN | OTG_GCCFG_VBUSASEN);
#endif
	dfu_main();

}

void dfu_event(void)
{
}
