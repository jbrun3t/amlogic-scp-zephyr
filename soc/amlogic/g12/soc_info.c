/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Boot-time data the SCP publishes for the AP:
 * - SoC identification in AO_SEC_SD_CFG8, read by U-Boot and Linux (meson-gx-socinfo): chip id
 *   [31:24], package [23:16], revision [15:8];
 * - thermal sensor calibration in AO_SEC_SD_CFG12 and AO_SEC_GP_CFG10, read by Linux
 *   (amlogic_thermal): trimmed flag byte [31:24] and the sensor's 16-bit trim from eFuse.
 * What differs between G12A, G12B and SM1 comes from the SoC's file (soc_info.h).
 */
#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/nvmem.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>
#include <soc.h>

#include "aml_soc_info.h"
#include "soc_info.h"

#define AO_SEC_SD_CFG12		0xff800230	/* DDR sensor calibration */
#define AO_SEC_GP_CFG10		0xff800268	/* CPU sensor calibration */
#define AO_CHIP_REV		0xff80007c
#define CHIP_ID			0xffd0814c
#define BOOTROM_PACKAGE		0xfffe7c10	/* package id, left by the BootROM */

#define CFG8_ID			GENMASK(31, 24)
#define CFG8_PACKAGE		GENMASK(23, 16)
#define CFG8_REVISION		GENMASK(15, 8)

#define THERMAL_TRIMMED		BIT(7)
#define THERMAL_TYPE		GENMASK(3, 2)

static const struct nvmem_cell thermal_flag = NVMEM_CELL_INIT(DT_NODELABEL(thermal_flag));
static const struct nvmem_cell thermal_cpu = NVMEM_CELL_INIT(DT_NODELABEL(thermal_cpu));
static const struct nvmem_cell thermal_ddr = NVMEM_CELL_INIT(DT_NODELABEL(thermal_ddr));

/* Revision letter of AO_CHIP_REV, as Amlogic's BL30 maps it */
static uint32_t chip_revision(void)
{
	uint32_t rev = sys_read32(AO_CHIP_REV);

	if (rev == 0x11111111) {
		return 0xa;
	}

	return rev == g12_soc_info.chip_rev_b ? 0xb : 0xc;
}

static void soc_id_init(void)
{
	uint8_t pkg = sys_read8(BOOTROM_PACKAGE);
	uint32_t cfg8 = sys_read32(AO_SEC_SD_CFG8);

	if (g12_soc_info.package_swapped) {
		pkg = (uint8_t)((pkg >> 4) | (pkg << 4));
	}
	cfg8 &= ~(CFG8_ID | CFG8_PACKAGE | CFG8_REVISION);
	cfg8 |= FIELD_PREP(CFG8_ID, sys_read32(CHIP_ID) & 0xff);
	cfg8 |= FIELD_PREP(CFG8_PACKAGE, pkg);
	cfg8 |= FIELD_PREP(CFG8_REVISION, chip_revision());
	sys_write32(cfg8, AO_SEC_SD_CFG8);
}

int aml_thermal_trim_init(void)
{
	uint8_t flag;
	uint16_t cpu, ddr;
	int ret;

	ret = nvmem_cell_read(&thermal_flag, &flag, 0, 1);
	if (ret) {
		return ret;
	}
	if (!(flag & THERMAL_TRIMMED) ||
	    (g12_soc_info.thermal_type_required && !(flag & THERMAL_TYPE))) {
		printk("scp: thermal sensors not calibrated\n");
		return -ENODATA;
	}

	ret = nvmem_cell_read(&thermal_cpu, &cpu, 0, 2);
	if (ret == 0) {
		ret = nvmem_cell_read(&thermal_ddr, &ddr, 0, 2);
	}
	if (ret) {
		return ret;
	}

	sys_write32((uint32_t)flag << 24 | cpu, AO_SEC_GP_CFG10);
	sys_write32((uint32_t)flag << 24 | ddr, AO_SEC_SD_CFG12);

	return 0;
}

void aml_soc_info_init(void)
{
	soc_id_init();
	aml_thermal_trim_init();
}
