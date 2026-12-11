/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Power-off standby. These boards have no power switch: "off" is a standby with the AP cores and
 * the board supplies off, the SCP waiting for a wake source, then the SoC reset with the supplies
 * back on (the watchdog reset leaves the AO GPIOs as they are).
 */
#include <zephyr/kernel.h>
#include <zephyr/sys/reboot.h>
#include <zephyr/sys/printk.h>

#include "scp.h"

void scp_sys_off(void)
{
	uint32_t alarm = scp_wake_alarm();
	const char *reason;

	/* only the system wake sources end the standby */
	aml_ap_power_cpus_wake_disarm(SCP_AML_AP_POWER);
	aml_ap_power_cpus_off(SCP_AML_AP_POWER);
	if (alarm) {
		printk("scp: off, wake on a key or in %u s\n", alarm);
	} else {
		printk("scp: off, wake on a key\n");
	}
	scp_board_standby_enter();

	reason = scp_wait_wake(true);
	scp_board_standby_leave();
	/* lost on the AML-S905D3-CC: the console output stays dead until the SoC reset */
	printk("scp: wake: %s\n", reason);
	k_busy_wait(2000);	/* let the UART send the line: the reset cuts it */
	sys_reboot(SYS_REBOOT_COLD);
}
