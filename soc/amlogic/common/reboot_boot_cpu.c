/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * SoC reset, as Amlogic's GXL BL30 (0x10003770) and AXG BL30 do it: the CPU and VDDEE rails stay as
 * they are. CPU0, powered down in standby, gets its power back first: the BootROM runs on it.
 */
#include <zephyr/device.h>
#include <zephyr/drivers/aml_ap_power.h>
#include <zephyr/kernel.h>

#include "aml_reset.h"

/* Any reboot type resets the whole SoC: the AP depends on the SCP. */
void sys_arch_reboot(int type)
{
	ARG_UNUSED(type);

	(void)aml_ap_power_boot_cpu_prepare(DEVICE_DT_GET(DT_NODELABEL(ap_power)));
	aml_soc_reset();
}
