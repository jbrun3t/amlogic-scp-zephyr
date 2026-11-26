/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * DRAM self-refresh for system suspend: every DMC port blocked, then the DMC moved to its stop
 * state, in which it puts the DRAM in self-refresh (DRAM state 3). The PHY and the DDR PLL keep
 * running.
 *
 * Amlogic's BL30 also writes 0x40 to DMC_DRAM_DFIINITCFG, waits for its bit 31 to clear, then
 * stops the DDR PLL; it waits for a DRAM state of 0 or 4 around the stop. Once the SPL or Amlogic's
 * BL2 set the DMC up, the DRAM state reads 2 in access and DFIINITCFG bit 31 stays set after the
 * 0x40 write: both waits never end, and that part is not reproduced.
 *
 * Nothing must reach the DRAM in between: every AP core is off.
 */
#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

#include "aml_power.h"
#include "g12_soc.h"

#define DMC_REQ_CTRL			0xff638000
#define DMC_CHAN_STS			0xff6380d8
#define DMC_DRAM_SCFG			0xff638650
#define DMC_DRAM_SCFG_STOP		2
#define DMC_DRAM_SCFG_GO		4
#define DMC_DRAM_STAT			0xff638654
#define DMC_DRAM_STAT_DRAM		GENMASK(7, 4)	/* 1 config, 2 access, 3 self-refresh */
#define DMC_DRAM_STAT_ACCESS		2
#define DMC_DRAM_STAT_SR		3
#define DDR_APB_SEC_CTRL		0xff63936c
#define DDR_APB_SEC_CTRL_SCP		0x00091911	/* Amlogic's value to drive the DMC */

#define DMC_TIMEOUT_US			100000

static uint32_t apb_sec_ctrl;

static uint32_t dram_state(void)
{
	return FIELD_GET(DMC_DRAM_STAT_DRAM, sys_read32(DMC_DRAM_STAT));
}

static int dram_go(void)
{
	sys_write32(DMC_DRAM_SCFG_GO, DMC_DRAM_SCFG);
	if (!WAIT_FOR(dram_state() == DMC_DRAM_STAT_ACCESS, DMC_TIMEOUT_US, k_busy_wait(1))) {
		printk("scp: dram: stat 0x%08x\n", sys_read32(DMC_DRAM_STAT));
		return -ETIMEDOUT;
	}
	sys_write32(~0u, DMC_REQ_CTRL);	/* every port on, as Amlogic's BL30 resumes it */
	sys_write32(apb_sec_ctrl, DDR_APB_SEC_CTRL);

	return 0;
}

int aml_dram_suspend(void)
{
	if (!WAIT_FOR(sys_read32(DMC_CHAN_STS) == g12_soc.dmc_chan_idle, DMC_TIMEOUT_US,
		      k_busy_wait(10))) {
		printk("scp: dram: channels busy 0x%08x\n", sys_read32(DMC_CHAN_STS));
		return -EBUSY;
	}

	apb_sec_ctrl = sys_read32(DDR_APB_SEC_CTRL);
	sys_write32(DDR_APB_SEC_CTRL_SCP, DDR_APB_SEC_CTRL);
	sys_write32(0, DMC_REQ_CTRL);
	sys_write32(DMC_DRAM_SCFG_STOP, DMC_DRAM_SCFG);
	if (!WAIT_FOR(dram_state() == DMC_DRAM_STAT_SR, DMC_TIMEOUT_US, k_busy_wait(1))) {
		printk("scp: dram: stat 0x%08x\n", sys_read32(DMC_DRAM_STAT));
		dram_go();
		return -ETIMEDOUT;
	}

	return 0;
}

int aml_dram_resume(void)
{
	return dram_go();
}
