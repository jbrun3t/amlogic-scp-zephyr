/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * GXBB: before a core powers down, wait as Amlogic's GXBB BL30 does (0x1000314c) for BL31 to
 * clear the word at +8 of the core's PSCI mailbox entry, at most 5 ms, then 1 ms, and power it down
 * whether or not it came. BL31 sets the word before its CPU_OFF request, the vendor one clears it
 * once the core is about to idle; mainline TF-A never clears it, so the wait always lasts 5 ms.
 */
#include <zephyr/kernel.h>
#include <zephyr/sys/sys_io.h>

#include "power_gx.h"

#define PSCI_MAILBOX_WFI(n)		(0xd9013f08 + 16U * (n))	/* AP SRAM, secure alias */
#define WFI_POLL_US			5
#define WFI_POLLS			1000
#define WFI_SETTLE_US			1000

int gx_cpu_wait_idle(unsigned int cpu)
{
	for (int i = 0; i < WFI_POLLS && sys_read32(PSCI_MAILBOX_WFI(cpu)) != 0U; i++) {
		k_busy_wait(WFI_POLL_US);
	}
	k_busy_wait(WFI_SETTLE_US);

	return 0;
}
