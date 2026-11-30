/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Open SCP firmware for the Amlogic G12A, G12B, SM1, GXL and GXBB: serves BL31's power requests.
 */
#include <zephyr/kernel.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#include "aml_wdt.h"
#include "scp.h"

#define CFG15_REBOOT_REASON	GENMASK(15, 12)	/* read by U-Boot */
#define CFG15_SCP_READY		GENMASK(21, 20)	/* polled by the loader and by BL31 */
#define REBOOT_REASON_COLD	0
#define REBOOT_REASON_DEFAULT	0xd

/*
 * BL31 leaves the reason of a reboot in AO_RTI_STATUS_REG3[3:0], which keeps its value over the
 * watchdog reset; publish it for U-Boot and arm the default for the next reset.
 */
static void reboot_reason_init(void)
{
	uint32_t reason = sys_read32(AO_RTI_STATUS_REG3) & 0xf;
	uint32_t cfg15 = sys_read32(AO_SEC_SD_CFG15);

	sys_write32((cfg15 & ~CFG15_REBOOT_REASON) | FIELD_PREP(CFG15_REBOOT_REASON, reason),
		    AO_SEC_SD_CFG15);
	sys_write32((sys_read32(AO_RTI_STATUS_REG3) & ~0xf) | REBOOT_REASON_DEFAULT,
		    AO_RTI_STATUS_REG3);
}

int main(void)
{
	int ret;

	aml_wdt_stop();
	reboot_reason_init();
	aml_soc_info_init(SCP_EFUSE);
	scp_wake_alarm_clear();

	ret = scpi_legacy_init();
	if (ret) {
		printk("scp: mailbox: %d\n", ret);
		return 0;
	}

	sys_write32(sys_read32(AO_SEC_SD_CFG15) | CFG15_SCP_READY, AO_SEC_SD_CFG15);
	printk("scp: ready\n");

	return 0;
}
