/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 */
#include <zephyr/kernel.h>
#include <zephyr/platform/hooks.h>
#include <zephyr/sys/sys_io.h>

/*
 * AP SRAM access control (AO_SEC_SHARED_AHB_SRAM_REGn_m, AO_SEC_AO_AHB_SRAM_REGn_m, undocumented).
 * At reset the non-secure AP faults on all of the SRAM at 0xc8000000. Amlogic's GXL BL30 writes
 * the whole set at boot (0x10002d4c); two of its values differ from the reset ones:
 * - SHARED_AHB_SRAM_REG3_2 = 0x3000: non-secure access to 0xc8013000-0xc80137ff, the SCPI shared
 *   memory of Linux, and nothing around it (measured on the AML-S905X-CC: 0xc8012ffc and
 *   0xc8013800 still fault). REG3 likely covers 0xc8010000-0xc8013fff, a bit per KiB.
 * - AO_AHB_SRAM_REG1_1 = 0x00ffff00: effect not determined.
 */
#define AO_SEC_SHARED_AHB_SRAM_REG3_2	0xc81001ec
#define SHARED_SRAM_NS_SCPI		0x00003000
#define AO_SEC_AO_AHB_SRAM_REG1_1	0xc81001fc
#define AO_SRAM_AMLOGIC			0x00ffff00

void soc_early_init_hook(void)
{
	sys_write32(SHARED_SRAM_NS_SCPI, AO_SEC_SHARED_AHB_SRAM_REG3_2);
	sys_write32(AO_SRAM_AMLOGIC, AO_SEC_AO_AHB_SRAM_REG1_1);
}
