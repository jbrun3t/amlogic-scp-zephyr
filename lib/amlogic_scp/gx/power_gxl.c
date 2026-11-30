/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * GXL: a core powers down once SYS_CPU_STATUS0 bit 17 + n shows it in WFI.
 */
#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

#include "power_gx.h"

#define SYS_CPU_STATUS0			0xc8834680
#define STATUS0_WFI(n)			BIT(17U + (n))

#define WFI_TIMEOUT_US			100000

int gx_cpu_wait_idle(unsigned int cpu)
{
	if (!WAIT_FOR((sys_read32(SYS_CPU_STATUS0) & STATUS0_WFI(cpu)) != 0U, WFI_TIMEOUT_US,
		      k_busy_wait(5))) {
		printk("scp: cpu%u not idle (status0 0x%08x)\n", cpu, sys_read32(SYS_CPU_STATUS0));
		return -ETIMEDOUT;
	}

	return 0;
}
