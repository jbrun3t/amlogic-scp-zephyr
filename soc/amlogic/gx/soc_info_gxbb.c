/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Boot-time data the SCP publishes for the AP:
 * - SoC identification in AO_SEC_SD_CFG8, read by U-Boot and Linux (meson-gx-socinfo): chip id
 *   [31:24] and revision [15:8], as Amlogic's GXBB BL30 fills it (0x10003748). It leaves the
 *   package [23:16] as it is;
 * - temperature sensor calibration in AO_SEC_SD_CFG12, as Amlogic's GXBB BL30 copies it on BL31's
 *   thermal sync (0x10003ca8): eFuse bytes 10 and 11, the 16-bit trim, in [15:0] and byte 13, the
 *   version, in [31:24]. Amlogic's [23:16] is a byte of its stack left unset: 0 here.
 */
#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/nvmem.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>
#include <soc.h>

#include "aml_soc_info.h"

#define AO_SEC_SD_CFG12		0xc8100230
#define CFG12_TRIM		GENMASK(15, 0)
#define CFG12_VERSION		GENMASK(31, 24)
#define ASSIST_HW_REV		0xc1107d4c	/* [7:0] chip id */
#define METAL_REVISION		0xc88345a8	/* Amlogic name unknown */

#define CFG8_ID			GENMASK(31, 24)
#define CFG8_REVISION		GENMASK(15, 8)

static const struct nvmem_cell thermal_trim = NVMEM_CELL_INIT(DT_NODELABEL(thermal_trim));
static const struct nvmem_cell thermal_version = NVMEM_CELL_INIT(DT_NODELABEL(thermal_version));

/* Revision letter, as Amlogic's GXBB BL30 maps the metal revision */
static uint32_t chip_revision(void)
{
	switch (sys_read32(METAL_REVISION)) {
	case 0x11111111:
		return 0xa;
	case 0x13311111:
		return 0xb;
	default:
		return 0xc;
	}
}

static void soc_id_init(void)
{
	uint32_t cfg8 = sys_read32(AO_SEC_SD_CFG8);

	cfg8 &= ~(CFG8_ID | CFG8_REVISION);
	cfg8 |= FIELD_PREP(CFG8_ID, sys_read32(ASSIST_HW_REV) & 0xff);
	cfg8 |= FIELD_PREP(CFG8_REVISION, chip_revision());
	sys_write32(cfg8, AO_SEC_SD_CFG8);
}

int aml_thermal_trim_init(void)
{
	uint16_t trim;
	uint8_t version;
	int ret;

	ret = nvmem_cell_read(&thermal_trim, &trim, 0, sizeof(trim));
	if (ret == 0) {
		ret = nvmem_cell_read(&thermal_version, &version, 0, sizeof(version));
	}
	if (ret) {
		return ret;
	}
	sys_write32(FIELD_PREP(CFG12_VERSION, version) | FIELD_PREP(CFG12_TRIM, trim),
		    AO_SEC_SD_CFG12);

	return 0;
}

void aml_soc_info_init(void)
{
	soc_id_init();
	aml_thermal_trim_init();
}
