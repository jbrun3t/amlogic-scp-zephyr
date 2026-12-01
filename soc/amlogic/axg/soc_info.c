/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Boot-time data the SCP publishes for the AP:
 * - SoC identification in AO_SEC_SD_CFG8, read by U-Boot and Linux (meson-gx-socinfo): chip id
 *   [31:24], package [23:16], revision [15:8], as Amlogic's AXG BL30 fills it;
 * - temperature sensor calibration in AO_SEC_SD_CFG12 and AO_SEC_GP_CFG10, as Amlogic's AXG BL30
 *   copies it on BL31's thermal sync, from eFuse bytes 10 to 20. Both words carry the version byte
 *   in [31:24]; AO_SEC_GP_CFG10 has the 16-bit trim in [15:0], AO_SEC_SD_CFG12 bytes 13 and 14 in
 *   [15:0] and, with a non-zero version, byte 20 in [23:16]. Amlogic leaves a byte of its stack
 *   unset in the [23:16] of AO_SEC_GP_CFG10, and of AO_SEC_SD_CFG12 without a version: 0 here. What
 *   reads these words on AXG is not known.
 */
#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/nvmem.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>
#include <soc.h>

#include "aml_soc_info.h"

#define AO_SEC_SD_CFG12		0xff800230
#define AO_SEC_GP_CFG10		0xff800268
#define ASSIST_HW_REV		0xffd0814c	/* [7:0] chip id */
#define AO_METAL_REVISION	0xff80007c
#define BOOTROM_PACKAGE		0xfffd3c10	/* package id, left by the BootROM */

#define CFG8_ID			GENMASK(31, 24)
#define CFG8_PACKAGE		GENMASK(23, 16)
#define CFG8_REVISION		GENMASK(15, 8)

#define THERMAL_VERSION		GENMASK(31, 24)
#define THERMAL_BYTE20		GENMASK(23, 16)

/* eFuse bytes in the thermal cell, which starts at byte 10 */
#define THERMAL_LEN		11
#define TRIM			0	/* bytes 10 and 11 */
#define VERSION			3	/* byte 13 */
#define CFG12_LOW		3	/* bytes 13 and 14 */
#define CFG12_BYTE20		10

static const struct nvmem_cell thermal = NVMEM_CELL_INIT(DT_NODELABEL(thermal));

/* Revision letter, as Amlogic's AXG BL30 maps the metal revision */
static uint32_t chip_revision(void)
{
	switch (sys_read32(AO_METAL_REVISION)) {
	case 0x11111111:
		return 0xa;
	case 0x11111131:
		return 0xb;
	default:
		return 0xc;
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
	uint8_t e[THERMAL_LEN];
	uint32_t version;
	int ret;

	ret = nvmem_cell_read(&thermal, e, 0, sizeof(e));
	if (ret) {
		return ret;
	}
	version = FIELD_PREP(THERMAL_VERSION, e[VERSION]);

	sys_write32(version | FIELD_PREP(THERMAL_BYTE20, e[VERSION] != 0U ? e[CFG12_BYTE20] : 0U) |
		    sys_get_le16(&e[CFG12_LOW]), AO_SEC_SD_CFG12);
	sys_write32(version | sys_get_le16(&e[TRIM]), AO_SEC_GP_CFG10);

	return 0;
}

void aml_soc_info_init(void)
{
	soc_id_init();
	aml_thermal_trim_init();
}
