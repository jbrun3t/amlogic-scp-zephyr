/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * DRAM self-refresh in system suspend, through the GXL DMC (S905X datasheet, DMC and PCTL
 * registers): the DMC stops taking requests, then its PCTL puts the DRAM to sleep (self-refresh)
 * and wakes it. The DDR PLL and PHY keep running.
 */
#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

#include "aml_power.h"

#define DMC_REQ_CTRL		0xc8838000	/* request enable of each port */
#define DMC_DRAM_SCTL		0xc8839004
#define SCTL_SLEEP		3
#define SCTL_WAKEUP		4
#define DMC_DRAM_STAT		0xc8839120
#define STAT_IDLE		GENMASK(14, 12)	/* DMC to PCTL interface, DPU, DCU idle */
#define STAT_STATE		GENMASK(2, 0)
#define STATE_ACCESS		3
#define STATE_LOW_POWER		5

#define DMC_TIMEOUT_US		100000

static uint32_t req_ctrl;

static uint32_t dram_state(void)
{
	return FIELD_GET(STAT_STATE, sys_read32(DMC_DRAM_STAT));
}

static int dram_wakeup(void)
{
	sys_write32(SCTL_WAKEUP, DMC_DRAM_SCTL);
	if (!WAIT_FOR(dram_state() == STATE_ACCESS, DMC_TIMEOUT_US, k_busy_wait(1))) {
		printk("scp: dram: stat 0x%08x\n", sys_read32(DMC_DRAM_STAT));
		return -ETIMEDOUT;
	}
	sys_write32(req_ctrl, DMC_REQ_CTRL);

	return 0;
}

int aml_dram_suspend(void)
{
	req_ctrl = sys_read32(DMC_REQ_CTRL);
	sys_write32(0, DMC_REQ_CTRL);
	if (!WAIT_FOR((sys_read32(DMC_DRAM_STAT) & STAT_IDLE) == STAT_IDLE, DMC_TIMEOUT_US,
		      k_busy_wait(1))) {
		printk("scp: dram: busy, stat 0x%08x\n", sys_read32(DMC_DRAM_STAT));
		sys_write32(req_ctrl, DMC_REQ_CTRL);
		return -EBUSY;
	}

	sys_write32(SCTL_SLEEP, DMC_DRAM_SCTL);
	if (!WAIT_FOR(dram_state() == STATE_LOW_POWER, DMC_TIMEOUT_US, k_busy_wait(1))) {
		printk("scp: dram: stat 0x%08x\n", sys_read32(DMC_DRAM_STAT));
		dram_wakeup();
		return -ETIMEDOUT;
	}

	return 0;
}

int aml_dram_resume(void)
{
	return dram_wakeup();
}
