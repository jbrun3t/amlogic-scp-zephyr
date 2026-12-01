/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Boot-time data the SCP publishes for the AP:
 * - SoC identification in AO_SEC_SD_CFG8, read by U-Boot and Linux (meson-gx-socinfo): chip id
 *   [31:24], package [23:16], revision [15:8], as Amlogic's GXL BL30 fills it (0x10004e90,
 *   0x100016f8);
 * - temperature sensor calibration in AO_SEC_SD_CFG12, which the SCP itself uses, as Amlogic's
 *   GXL BL30 copies it (0x10003214): eFuse bytes 10 to 13, the 16-bit trim then the version.
 */
#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/nvmem.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>
#include <soc.h>

#include "aml_soc_info.h"

#define AO_SEC_SD_CFG12		0xc8100230
#define ASSIST_HW_REV		0xc1107d4c	/* [7:0] chip id */
#define METAL_REVISION		0xc88345a8	/* Amlogic name unknown */
#define BOOTROM_PACKAGE		0xd9013c0f	/* package id, left by the BootROM */
/* A BootROM code word that tells revision A from B */
#define BOOTROM_REV_A_WORD	0xd9013dfc

#define CFG8_ID			GENMASK(31, 24)
#define CFG8_PACKAGE		GENMASK(23, 16)
#define CFG8_REVISION		GENMASK(15, 8)

static const struct nvmem_cell thermal = NVMEM_CELL_INIT(DT_NODELABEL(thermal));

/* Revision letter, as Amlogic's GXL BL30 maps the metal revision */
static uint32_t chip_revision(void)
{
	uint32_t word;

	switch (sys_read32(METAL_REVISION)) {
	case 0x01111111:
		/* revision A and B share the metal revision: the BootROM differs */
		word = sys_read32(BOOTROM_REV_A_WORD);
		return word == 0x940004f1 || word == 0x52800022 ? 0xa : 0xb;
	case 0x01111311:
		return 0xc;
	case 0x01111331:
		return 0xd;
	default:
		return 0xe;
	}
}

static void soc_id_init(void)
{
	uint32_t cfg8 = sys_read32(AO_SEC_SD_CFG8);

	cfg8 &= ~(CFG8_ID | CFG8_PACKAGE | CFG8_REVISION);
	cfg8 |= FIELD_PREP(CFG8_ID, sys_read32(ASSIST_HW_REV) & 0xff);
	cfg8 |= FIELD_PREP(CFG8_PACKAGE, sys_read8(BOOTROM_PACKAGE));
	cfg8 |= FIELD_PREP(CFG8_REVISION, chip_revision());
	sys_write32(cfg8, AO_SEC_SD_CFG8);
}

int aml_thermal_trim_init(void)
{
	uint32_t trim;
	int ret;

	ret = nvmem_cell_read(&thermal, &trim, 0, sizeof(trim));
	if (ret) {
		return ret;
	}
	sys_write32(trim, AO_SEC_SD_CFG12);

	return 0;
}

void aml_soc_info_init(void)
{
	soc_id_init();
	aml_thermal_trim_init();
}
