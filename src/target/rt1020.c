#include "general.h"
#include "target.h"
#include "target_internal.h"
#include "cortexm.h"
#include "rt1020_ram_driver_types.h"
#include "rt1020_ram_driver_qspi.h"
#include "rt1020_ram_driver_emmc.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-value"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-function"

#define FLASH_BLOCK_SIZE_SECTOR_4K		0x1000U
#define FLASH_BLOCK_SIZE_32K			0x8000U
#define FLASH_BLOCK_SIZE_64K			0x10000U

#define FLASH_WRITE_SIZE				0x8000U

#define RT1021_RAM_DRV_ADDR				0x20000400
#define RT1021_VTOR_ADDR				0xE000ED08

#define IMXRTx00_ROM_FINGERPRINT_ADDR  0x0301a000u
#define IMXRT10xx_ROM_FINGERPRINT_ADDR 0x0020a000u
#define IMXRT11xx_ROM_FINGERPRINT_ADDR 0x0021a000u

#define IMXRT5xx_ROM_FINGERPRINT UINT32_C(0x669ff643)
#define IMXRT6xx_ROM_FINGERPRINT UINT32_C(0xf2406510)

#define IMXRT1011_ROM_FINGERPRINT UINT32_C(0xf88d10c9)
#define IMXRT102x_ROM_FINGERPRINT UINT32_C(0xe9dd9a03)
#define IMXRT105x_ROM_FINGERPRINT UINT32_C(0x2101eb10)
#define IMXRT106x_ROM_FINGERPRINT UINT32_C(0x80dbf000)

#define IMXRT117x_ROM_FINGERPRINT UINT32_C(0x9909a810)

#define IMXRT5xx_FLEXSPI1_BASE  UINT32_C(0x4013c000)
#define IMXRT6xx_FLEXSPI1_BASE  UINT32_C(0x40134000)
#define IMXRT1011_FLEXSPI1_BASE UINT32_C(0x400a0000)
#define IMXRT102x_FLEXSPI1_BASE UINT32_C(0x402a8000)
#define IMXRT104x_FLEXSPI1_BASE UINT32_C(0x402a8000)
#define IMXRT105x_FLEXSPI1_BASE UINT32_C(0x402a8000)
#define IMXRT106x_FLEXSPI1_BASE UINT32_C(0x402a8000)
#define IMXRT116x_FLEXSPI1_BASE UINT32_C(0x400cc000)
#define IMXRT117x_FLEXSPI1_BASE UINT32_C(0x400cc000)

#define IMXRT_SRC_BASE					UINT32_C(0x400f8000)
#define IMXRT_SRC_BOOT_MODE1			(IMXRT_SRC_BASE + 0x004U)

#define IMXRT_NAME_MAX_LENGTH			16

// enum ID_MIMXRT {
// 	ID_MIMXRT1020  = 0x88C      //i.MX RT1020 Processor Reference Manual p.176 i.MX JTAG ID 088C_401Dh
// };

typedef enum {
	BOOT_SRC_FLEX_SPI,
	BOOT_SRC_SDCARD,
	BOOT_SRC_EMMC,
	BOOT_SRC_NAND,
	BOOT_SRC_PARAL_NOR,
} MIMXRT_BOOT_SRC_t;

typedef struct imxrt_priv {
	MIMXRT_BOOT_SRC_t boot_source;
	uint16_t chip_id;
	uint32_t flexspi_base;
	// uint32_t mpu_state;
	// uint32_t flexspi_lut_state;
	// uint16_t flexspi_cached_commands[4];
	// imxrt_flexspi_lut_insn_s flexspi_prg_seq_state[4][8];
	// bool flash_in_package;
	char name[IMXRT_NAME_MAX_LENGTH];
	uint8_t* ram_driver;
	uint32_t ram_driver_size;
} imxrt_priv_s;

static target_s *target;

static bool imxrt_ident_device(target_s *const target)
{
	imxrt_priv_s *const priv = (imxrt_priv_s *)target->target_storage;
	/*
	 * The iMXRT series doesn't have a device id register. Instead, the NXP universal flash loader
	 * uses known ROM values at a particular address to differentiate the devices. That code uses
	 * three locations but only one location is actually needed.
	 * https://github.com/nxp-mcuxpresso/i.mxrt-ufl/blob/main/src/ufl_find_target.c
	 */
	uint32_t rom_location = 0;
	const uint16_t cpuid_partno = target->cpuid & CORTEX_CPUID_PARTNO_MASK;
	if (cpuid_partno == CORTEX_M33)
		rom_location = IMXRTx00_ROM_FINGERPRINT_ADDR;
	else if (cpuid_partno == CORTEX_M7) {
		if (target->part_id == 0x88c6U)
			rom_location = IMXRT11xx_ROM_FINGERPRINT_ADDR;
		else
			rom_location = IMXRT10xx_ROM_FINGERPRINT_ADDR;
	} else {
		DEBUG_ERROR("Unknown core %04x\n", cpuid_partno);
		return false;
	}

	const uint32_t fingerprint = target_mem32_read32(target, rom_location);
	switch (fingerprint) {
	case IMXRT5xx_ROM_FINGERPRINT:
		priv->chip_id = 500;
		priv->flexspi_base = IMXRT5xx_FLEXSPI1_BASE;
		break;
	case IMXRT6xx_ROM_FINGERPRINT:
		priv->chip_id = 600;
		priv->flexspi_base = IMXRT6xx_FLEXSPI1_BASE;
		break;

	case IMXRT1011_ROM_FINGERPRINT:
		priv->chip_id = 1011;
		priv->flexspi_base = IMXRT1011_FLEXSPI1_BASE;
		break;
	case IMXRT102x_ROM_FINGERPRINT:
		// The 1015 is actually a 1021.
		priv->chip_id = 1021;
		priv->flexspi_base = IMXRT102x_FLEXSPI1_BASE;
		break;
	case IMXRT105x_ROM_FINGERPRINT:
		priv->chip_id = 1052;
		priv->flexspi_base = IMXRT105x_FLEXSPI1_BASE;
		break;
	case IMXRT106x_ROM_FINGERPRINT:
		// The 1042 is actually a 1062.
		priv->chip_id = 1062;
		priv->flexspi_base = IMXRT106x_FLEXSPI1_BASE;
		break;

	case IMXRT117x_ROM_FINGERPRINT:
		priv->chip_id = 1176;
		priv->flexspi_base = IMXRT117x_FLEXSPI1_BASE;
		break;
	default:
		DEBUG_TARGET("Unknown ROM fingerprint at %08" PRIx32 " = %08" PRIx32 "\n", rom_location, fingerprint);
		break;
	}

	DEBUG_TARGET("%s: %u\n", __func__, priv->chip_id);

	/* TODO: Check for in package flash. */
	return true;
}

static MIMXRT_BOOT_SRC_t imxrt_boot_source(const uint32_t boot_cfg)
{
	/*
	 * See table 9-9 in §9.6, pg210 of the reference manual for how all these constants and masks were derived.
	 * The bottom 8 bits of boot_cfg must be the value of register BOOT_CFG1.
	 * The boot source is the upper 4 bits of this register (BOOT_CFG1[7:4])
	 */
	const uint8_t boot_src = boot_cfg & 0xf0U;
	if (boot_src == 0x00U)
		return BOOT_SRC_FLEX_SPI;
	if ((boot_src & 0xc0U) == 0x40U)
		return BOOT_SRC_SDCARD;
	if ((boot_src & 0xc0U) == 0x80U)
		return BOOT_SRC_EMMC;
	if ((boot_src & 0xe0U) == 0x20U)
		return BOOT_SRC_NAND;
	if (boot_src == 0x10U)
		return BOOT_SRC_PARAL_NOR;

	/* The only upper bits combination not tested by this point is 0b11xx. */
	return BOOT_SRC_FLEX_SPI;
}

static void mimxrt_ram_drv_write_block(RT1021_RamDrv_ControlBlock_t* RamDrv_CtrlBlock)
{
	if(target != NULL)
	{
		target_mem32_write32(target, ADDR_SRAM_OC_FW_SRC_ADDR, RamDrv_CtrlBlock->SrcAddr);
		target_mem32_write32(target, ADDR_SRAM_OC_FW_WR_ADDR, RamDrv_CtrlBlock->WriteAddr);
		target_mem32_write32(target, ADDR_SRAM_OC_FW_SIZE, RamDrv_CtrlBlock->WriteSize);
		target_mem32_write32(target, ADDR_SRAM_OC_FW_CMD, RamDrv_CtrlBlock->Cmd);
	}
}

static void mimxrt_ram_drv_read_status(RT1021_RamDrv_StatusBlock_t* RamDrv_StatusBlock)
{
	if(target != NULL)
	{
		RamDrv_StatusBlock->BytesWritten = target_mem32_read32(target, ADDR_SRAM_OC_STATUS_BYTES);
		RamDrv_StatusBlock->Status = target_mem32_read32(target, ADDR_SRAM_OC_STATUS_STATUS);
	}
}

static void mimxrt_ram_drv_clear_status(void)
{
	if(target != NULL)
	{
		target_mem32_write32(target, ADDR_SRAM_OC_STATUS_BYTES, 0x00000000);
		target_mem32_write32(target, ADDR_SRAM_OC_STATUS_STATUS, 0x00000000);
	}
}

static bool mimxrt_cmd_test(target_s *t, int argc, const char **argv);

const command_s mimxrt_cmd_list[] = {
	{"test_command", (cmd_handler_fn)mimxrt_cmd_test, "Just for custom command test"},
	{NULL, NULL, NULL}
};

// platform_pace_poll

static bool mimxrt_enter_flash_mode(target_s *t)
{
	target_reset(t);
	target_halt_request(t);

	target_addr_t watch;
	target_halt_reason_e reason = TARGET_HALT_RUNNING;

	uint32_t timeoutCnt = 5;
	reason = target_halt_poll(t, &watch);
	while(reason == TARGET_HALT_RUNNING && timeoutCnt > 0)
	{
		target_reset(t);
		target_halt_request(t);
		platform_delay(3);
		reason = target_halt_poll(t, &watch);
		timeoutCnt--;
	}

	if(reason == TARGET_HALT_RUNNING)
	{
		DEBUG_WARN("RT1021: Can't stop the target (enter flash)!");
		return false;
	}

	imxrt_priv_s *const priv = (imxrt_priv_s *)target->target_storage;

	target_mem32_write(t, RT1021_RAM_DRV_ADDR, priv->ram_driver, priv->ram_driver_size);

	// for(uint32_t i = 0; i < priv->ram_driver_size; i++)
	// {
	// 	if(target_mem_read8(t, RT1021_RAM_DRV_ADDR + i) != priv->ram_driver[i])
	// 	{
	// 		tc_printf(t, "Verify failed at addr: %x, checked %d bytes\n", RT1021_RAM_DRV_ADDR + i, i);
	// 		break;
	// 	}
	// }

	// tc_printf(t, "mem write Written %d bytes to RAM at addr: %x\n", priv->ram_driver_size, RT1021_RAM_DRV_ADDR);

	mimxrt_ram_drv_clear_status();

	target_mem32_write32(t, RT1021_VTOR_ADDR, RT1021_RAM_DRV_ADDR);
	uint32_t regs[t->regs_size / 4U];
	target_regs_read(t, regs);

	uint32_t spApp = target_mem32_read32(t, RT1021_RAM_DRV_ADDR);
	// regs[CORTEX_REG_SP] = spApp;
	regs[CORTEX_REG_PSP] = spApp;
	regs[CORTEX_REG_MSP] = spApp;

	uint32_t pcApp = target_mem32_read32(t, RT1021_RAM_DRV_ADDR + 4);
	regs[CORTEX_REG_PC] = pcApp;

	target_regs_write(t, regs);
	target_halt_resume(t, false);

	platform_delay(100);

	timeoutCnt = 3000;
	RT1021_RamDrv_StatusBlock_t RamDrv_StatusBlock = {0};
	while(RamDrv_StatusBlock.Status != STATUS_WAIT_CMD && timeoutCnt > 0)
	{
		platform_delay(1);
		mimxrt_ram_drv_read_status(&RamDrv_StatusBlock);
		timeoutCnt--;
	}

	if(RamDrv_StatusBlock.Status != STATUS_WAIT_CMD)
	{
		DEBUG_WARN("RT1021: Flash Drv is not running!");
		return false;
	}

	return true;
}

static bool mimxrt_exit_flash_mode(target_s *t)
{
	target_halt_request(t);
	target_addr_t watch;
	target_halt_reason_e reason = TARGET_HALT_RUNNING;

	uint32_t timeoutCnt = 5;
	reason = target_halt_poll(t, &watch);
	while(reason == TARGET_HALT_RUNNING && timeoutCnt > 0)
	{
		target_halt_request(t);
		platform_delay(3);
		reason = target_halt_poll(t, &watch);
		timeoutCnt--;
	}

	if(reason == TARGET_HALT_RUNNING)
	{
		DEBUG_WARN("RT1021: Can't stop the target (exit flash)!");
		return false;
	}
	return true;
}

bool mimxrt_flash_erase(target_flash_s *f, target_addr_t addr, size_t len)
{
	(void*)f;

	RT1021_RamDrv_ControlBlock_t RamDrv_CtrlBlock = {
		.WriteAddr = addr,
		.SrcAddr = 0,
		.WriteSize = len,
		.Cmd = CMD_WAIT_CMD
	};

	imxrt_priv_s *const priv = (imxrt_priv_s *)target->target_storage;
	if(priv->boot_source == BOOT_SRC_EMMC)
	{
		if(RamDrv_CtrlBlock.WriteAddr >= f->start)
			RamDrv_CtrlBlock.WriteAddr -= f->start;
	}

	mimxrt_ram_drv_write_block(&RamDrv_CtrlBlock);

	uint32_t timeoutCnt = 500;
	RT1021_RamDrv_StatusBlock_t RamDrv_StatusBlock = {0};
	while(RamDrv_StatusBlock.Status != STATUS_WAIT_CMD && timeoutCnt > 0)
	{
		platform_delay(1);
		mimxrt_ram_drv_read_status(&RamDrv_StatusBlock);
		timeoutCnt--;
	}

	if(RamDrv_StatusBlock.Status != STATUS_WAIT_CMD)
	{
		DEBUG_WARN("RT1021: Flash Drv is not waiting in erase!");
		return false;
	}

	RamDrv_CtrlBlock.Cmd = CMD_ERASE;
	mimxrt_ram_drv_write_block(&RamDrv_CtrlBlock);
	timeoutCnt = 500;
	while(RamDrv_StatusBlock.Status != STATUS_ERASE_DONE && timeoutCnt > 0)
	{
		platform_delay(3);
		mimxrt_ram_drv_read_status(&RamDrv_StatusBlock);
		timeoutCnt--;
	}

	return RamDrv_StatusBlock.Status == STATUS_ERASE_DONE;
}

bool mimxrt_flash_write(target_flash_s *f, target_addr_t dest, const void *src, size_t len)
{
	RT1021_RamDrv_ControlBlock_t RamDrv_CtrlBlock = {
		.WriteAddr = dest,
		.SrcAddr = ADDR_SRAM_OC_FW_SRC,
		.WriteSize = len < f->writesize ? len : f->writesize,
		.Cmd = CMD_WAIT_CMD
	};

	imxrt_priv_s *const priv = (imxrt_priv_s *)target->target_storage;
	if(priv->boot_source == BOOT_SRC_EMMC)
	{
		if(RamDrv_CtrlBlock.WriteAddr >= f->start)
			RamDrv_CtrlBlock.WriteAddr -= f->start;
	}

	uint32_t timeoutCnt;
	RT1021_RamDrv_StatusBlock_t RamDrv_StatusBlock = {0};

	uint32_t bytesWritten = 0;
	while(bytesWritten < RamDrv_CtrlBlock.WriteSize)
	{
		RamDrv_CtrlBlock.Cmd = CMD_WAIT_CMD;
		mimxrt_ram_drv_write_block(&RamDrv_CtrlBlock);

		target_mem32_write(target, RamDrv_CtrlBlock.SrcAddr, (const void*)((uint8_t*)src + bytesWritten), RamDrv_CtrlBlock.WriteSize);

		timeoutCnt = 500;
		while(RamDrv_StatusBlock.Status != STATUS_WAIT_CMD && timeoutCnt > 0)
		{
			platform_delay(1);
			mimxrt_ram_drv_read_status(&RamDrv_StatusBlock);
			timeoutCnt--;
		}

		if(RamDrv_StatusBlock.Status != STATUS_WAIT_CMD)
		{
			DEBUG_WARN("RT1021: Flash Drv is not waiting in write!");
			return false;
		}

		RamDrv_CtrlBlock.Cmd = CMD_WRITE;
		mimxrt_ram_drv_write_block(&RamDrv_CtrlBlock);
		timeoutCnt = 500;
		while(RamDrv_StatusBlock.Status != STATUS_WR_DONE && timeoutCnt > 0)
		{
			platform_delay(1);
			mimxrt_ram_drv_read_status(&RamDrv_StatusBlock);
			timeoutCnt--;
		}

		if(RamDrv_StatusBlock.Status != STATUS_WR_DONE)
		{
			DEBUG_WARN("RT1021: Flash Drv error while writing!");
			break;
		}

		bytesWritten += RamDrv_CtrlBlock.WriteSize;
		RamDrv_CtrlBlock.WriteAddr += bytesWritten;
	}

	return RamDrv_StatusBlock.Status == STATUS_WR_DONE;
}

static void mimxrt_add_flash(target_s *t, uint32_t addr, size_t length, size_t blocksize)
{
	target_flash_s *flash = calloc(1, sizeof(*flash));

	if (!flash) {			/* calloc failed: heap exhaustion */
		DEBUG_WARN("calloc: failed in %s\n", __func__);
		return;
	}

	DEBUG_WARN("mimxrt_add_flash");

	flash->start = addr;
	flash->length = length;
	flash->blocksize = blocksize;
	flash->write = mimxrt_flash_write;
	flash->writesize = FLASH_WRITE_SIZE;	//0x1000U;
	flash->erase = mimxrt_flash_erase;
	flash->erased = 0xffU;
	target_add_flash(t, flash);
}

static bool mimxrt_attach(target_s *t)	//attach 1
{
	if (!cortexm_attach(t))
	{
		DEBUG_WARN("RT1021: Error attach!");
		return false;
	}

	target = t;

	target_add_ram32(t, 0x00000000, 0x10000); /* SRAM_ITC Ram,  64 k */
	target_add_ram32(t, 0x20000080U, 0xFF80); /* SRAM_DTC Ram, 64 k */
	target_add_ram32(t, 0x20200000, 0x20000); /* SRAM_OC Ram, 128 k */

	// target_add_ram32(t, 0x80000000, 0x80000); /* RAM4 Ram,  512 k */
	// target_add_ram32(t, 0x81e00000, 0x20000); /* RAM5 Ram, 128 k */

	imxrt_priv_s *const priv = (imxrt_priv_s *)target->target_storage;

	if (priv->boot_source == BOOT_SRC_FLEX_SPI)
		mimxrt_add_flash(t, 0x60000000, 0x800000, FLASH_BLOCK_SIZE_64K);
	else if (priv->boot_source == BOOT_SRC_EMMC)
		mimxrt_add_flash(t, 0x80000000, 0x800000, FLASH_BLOCK_SIZE_64K);

	return true;
}

bool mimxrt1020_probe(target_s *const target)	//mon swdp_scan
{
	imxrt_priv_s *priv = calloc(1, sizeof(imxrt_priv_s));
	if (!priv) { /* calloc faled: heap exhaustion */
		DEBUG_WARN("calloc: failed in %s\n", __func__);
		return false;
	}
	target->target_storage = priv;
	target->target_options |= TOPT_INHIBIT_NRST;

	if (!imxrt_ident_device(target))
		return false;

	snprintf(priv->name, IMXRT_NAME_MAX_LENGTH, "i.MXRT%u", priv->chip_id);
	target->driver = priv->name;

	// target->driver = mimxrt_driver_str;
	target->attach = mimxrt_attach;
	// target->mass_erase = lpc43x0_spi_mass_erase;
	target->enter_flash_mode = mimxrt_enter_flash_mode;
	target->exit_flash_mode = mimxrt_exit_flash_mode;

	const uint32_t boot_cfg = target_mem32_read32(target, IMXRT_SRC_BOOT_MODE1);
	priv->boot_source = imxrt_boot_source(boot_cfg);

	switch (priv->boot_source)
	{
		case BOOT_SRC_FLEX_SPI:
			priv->ram_driver = (uint8_t*)rt1020_ram_driver_qspi;
			priv->ram_driver_size = sizeof(rt1020_ram_driver_qspi);
			DEBUG_TARGET("-> booting from SPI Flash (FlexSPI)\n");
			break;
		case BOOT_SRC_SDCARD:
			DEBUG_TARGET("-> booting from SD Card\n");
			break;
		case BOOT_SRC_EMMC:
			priv->ram_driver = (uint8_t*)rt1020_ram_driver_emmc;
			priv->ram_driver_size = sizeof(rt1020_ram_driver_emmc);
			DEBUG_TARGET("-> booting from eMMC via uSDHC\n");
			break;
		case BOOT_SRC_NAND:
			DEBUG_TARGET("-> booting from SLC NAND via SEMC\n");
			break;
		case BOOT_SRC_PARAL_NOR:
			DEBUG_TARGET("-> booting from parallel Flash (NOR) via SEMC\n");
			break;
	}

	target_add_commands(target, mimxrt_cmd_list, target->driver);
	return true;
}

static bool mimxrt_cmd_test(target_s *t, int argc, const char **argv)
{
	// (void*)t;
	(void)argc;
	(void*)argv;
/*
	target_mem32_write(t, ADDR_SRAM_OC_FW, test_bin, sizeof(test_bin));
	target_mem32_write32(t, ADDR_SRAM_OC_FW_SIZE, sizeof(test_bin));
	target_mem32_write32(t, ADDR_SRAM_OC_FW_MARK, FW_NEED_TO_UPDATE_MARK);
*/

	imxrt_priv_s *const priv = (imxrt_priv_s *)target->target_storage;
	target_mem32_write(t, RT1021_RAM_DRV_ADDR, priv->ram_driver, priv->ram_driver_size);
	// for(uint32_t i = 0; i < priv->ram_driver_size; i++)
	// {
	// 	if(target_mem_read8(t, RT1021_RAM_DRV_ADDR + i) != priv->ram_driver[i])
	// 	{
	// 		tc_printf(t, "Verify failed at addr: %x, checked %d bytes\n", RT1021_RAM_DRV_ADDR + i, i);
	// 		break;
	// 	}
	// }

	// tc_printf(t, "mem write Written %d bytes to RAM at addr: %x\n", priv->ram_driver_size, RT1021_RAM_DRV_ADDR);

	target_mem32_write32(t, RT1021_VTOR_ADDR, RT1021_RAM_DRV_ADDR);
	uint32_t regs[t->regs_size / 4U];
	target_regs_read(t, regs);

	uint32_t spApp = target_mem32_read32(t, RT1021_RAM_DRV_ADDR);
	// regs[CORTEX_REG_SP] = spApp;
	regs[CORTEX_REG_PSP] = spApp;
	regs[CORTEX_REG_MSP] = spApp;

	uint32_t pcApp = target_mem32_read32(t, RT1021_RAM_DRV_ADDR + 4);
	regs[CORTEX_REG_PC] = pcApp;

	target_regs_write(t, regs);

	target_halt_resume(t, false);
	// tc_printf(t, "PC: 0x%x", cortexm_pc_read(t));
/*
	uint32_t fwMark = target_mem32_read32(t, ADDR_SRAM_OC_FW_MARK);
	uint32_t counter = 500;
	while(fwMark == FW_NEED_TO_UPDATE_MARK && counter > 0)
	{
		fwMark = target_mem32_read32(t, ADDR_SRAM_OC_FW_MARK);
		platform_delay(10);
		counter--;
	}
*/
	uint32_t bytesWritten = 0;
	RT1021_RamDrv_ControlBlock_t RamDrv_CtrlBlock = {
		.WriteAddr = 0x60050000,
		.SrcAddr = ADDR_SRAM_OC_FW_SRC,
		.WriteSize = 0x4000U,
		.Cmd = CMD_WRITE
	};
/*
	RT1021_RamDrv_StatusBlock_t RamDrv_StatusBlock = {};

	while(bytesWritten < (sizeof(test_bin) + RamDrv_CtrlBlock.WriteSize))
	{
		target_mem32_write(t, RamDrv_CtrlBlock.SrcAddr, test_bin + bytesWritten, RamDrv_CtrlBlock.WriteSize);
		mimxrt_ram_drv_write_block(&RamDrv_CtrlBlock);

		uint32_t counter = 500;
		mimxrt_ram_drv_read_status(&RamDrv_StatusBlock);
		while(RamDrv_StatusBlock.Status != STATUS_WR_DONE && counter > 0)
		{
			platform_delay(3);
			mimxrt_ram_drv_read_status(&RamDrv_StatusBlock);
			counter--;
		}

		if(RamDrv_StatusBlock.Status != STATUS_WR_DONE)
			return false;

		bytesWritten += RamDrv_CtrlBlock.WriteSize;
		RamDrv_CtrlBlock.WriteAddr += bytesWritten;
	}
	target_halt_request(t);
*/
	return true;
}

#pragma GCC diagnostic pop

// make PROBE_HOST=f411 TARGETS=stm32/f4 BMP_BOOTLOADER=1 OPT_FLAGS=-O0
// make PROBE_HOST=f411 TARGETS=stm32/f4 OPT_FLAGS=-O0
