/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 */
#include <zephyr/kernel.h>
#include <zephyr/platform/hooks.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

/*
 * AP SRAM access control (AO_SEC_SHARED_AHB_SRAM_REGn_m, AO_SEC_AO_AHB_SRAM_REGn_m, undocumented),
 * the values Amlogic's GXBB BL30 writes at boot (0x10003a90). Their reset values are not known on
 * GXBB: the whole set is written. Compared with GXL, AO_AHB_SRAM_REG1_0 is 0xffffffff instead of 0
 * and AO_AHB_SRAM_REG1_1 0x00ffffff instead of 0x00ffff00, effects not determined;
 * SHARED_AHB_SRAM_REG3_2 = 0x3000 opens the SCPI shared memory of Linux to the non-secure AP, as
 * measured on GXL.
 */
#define AO_SEC_SHARED_AHB_SRAM_REG0_0	0xc81001c0

static const uint32_t sram_access[] = {
	0xffffffff, 0xffffffff, 0x0000ffff,	/* SHARED_AHB_SRAM_REG0_0..REG0_2 */
	0x00000000, 0x00000000, 0x00000000,	/* SHARED_AHB_SRAM_REG1_0..REG1_2 */
	0xffffffff, 0xffffffff, 0x0000ffff,	/* SHARED_AHB_SRAM_REG2_0..REG2_2 */
	0x00000000, 0x00000000, 0x00003000,	/* SHARED_AHB_SRAM_REG3_0..REG3_2 */
	0xffffffff, 0x00ffffff,			/* AO_AHB_SRAM_REG0_0, REG0_1 */
	0xffffffff, 0x00ffffff,			/* AO_AHB_SRAM_REG1_0, REG1_1 */
};

void soc_early_init_hook(void)
{
	for (size_t i = 0; i < ARRAY_SIZE(sram_access); i++) {
		sys_write32(sram_access[i], AO_SEC_SHARED_AHB_SRAM_REG0_0 + 4 * i);
	}
}
