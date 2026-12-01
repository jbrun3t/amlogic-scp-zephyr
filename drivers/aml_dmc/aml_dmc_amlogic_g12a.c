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
 *
 * G12A, SM1 and G12B differ in the DMC_CHAN_STS value of idle ports: values as Amlogic's BL30
 * uses them (G12B: 0x10003648; G12A and SM1, one image for both: g12a_v1.1.3379 0x10003314,
 * g12a_v1.1.3390 0x10003438).
 */
#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/drivers/aml_dmc.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

/* DMC registers (dmc) */
#define DMC_REQ_CTRL			0x000
#define DMC_CHAN_STS			0x0d8
#define DMC_DRAM_SCFG			0x650
#define DMC_DRAM_SCFG_STOP		2
#define DMC_DRAM_SCFG_GO		4
#define DMC_DRAM_STAT			0x654
#define DMC_DRAM_STAT_DRAM		GENMASK(7, 4)	/* 1 config, 2 access, 3 self-refresh */
#define DMC_DRAM_STAT_ACCESS		2
#define DMC_DRAM_STAT_SR		3
/* DDR_APB_SEC_CTRL (apb_sec) */
#define DDR_APB_SEC_CTRL_SCP		0x00091911	/* Amlogic's value to drive the DMC */

#define DMC_TIMEOUT_US			100000

struct aml_dmc_g12a_config {
	mm_reg_t dmc;
	mm_reg_t apb_sec;
	/* DMC_CHAN_STS once every DMC port is idle */
	uint32_t chan_idle;
};

struct aml_dmc_g12a_data {
	uint32_t apb_sec_ctrl;
};

static uint32_t dram_state(const struct aml_dmc_g12a_config *cfg)
{
	return FIELD_GET(DMC_DRAM_STAT_DRAM, sys_read32(cfg->dmc + DMC_DRAM_STAT));
}

static int dram_go(const struct device *dev)
{
	const struct aml_dmc_g12a_config *cfg = dev->config;
	struct aml_dmc_g12a_data *data = dev->data;

	sys_write32(DMC_DRAM_SCFG_GO, cfg->dmc + DMC_DRAM_SCFG);
	if (!WAIT_FOR(dram_state(cfg) == DMC_DRAM_STAT_ACCESS, DMC_TIMEOUT_US, k_busy_wait(1))) {
		printk("scp: dram: stat 0x%08x\n", sys_read32(cfg->dmc + DMC_DRAM_STAT));
		return -ETIMEDOUT;
	}
	sys_write32(~0u, cfg->dmc + DMC_REQ_CTRL);	/* every port on, as Amlogic's BL30 resumes it */
	sys_write32(data->apb_sec_ctrl, cfg->apb_sec);

	return 0;
}

static int aml_dmc_g12a_suspend(const struct device *dev)
{
	const struct aml_dmc_g12a_config *cfg = dev->config;
	struct aml_dmc_g12a_data *data = dev->data;

	if (!WAIT_FOR(sys_read32(cfg->dmc + DMC_CHAN_STS) == cfg->chan_idle, DMC_TIMEOUT_US,
		      k_busy_wait(10))) {
		printk("scp: dram: channels busy 0x%08x\n", sys_read32(cfg->dmc + DMC_CHAN_STS));
		return -EBUSY;
	}

	data->apb_sec_ctrl = sys_read32(cfg->apb_sec);
	sys_write32(DDR_APB_SEC_CTRL_SCP, cfg->apb_sec);
	sys_write32(0, cfg->dmc + DMC_REQ_CTRL);
	sys_write32(DMC_DRAM_SCFG_STOP, cfg->dmc + DMC_DRAM_SCFG);
	if (!WAIT_FOR(dram_state(cfg) == DMC_DRAM_STAT_SR, DMC_TIMEOUT_US, k_busy_wait(1))) {
		printk("scp: dram: stat 0x%08x\n", sys_read32(cfg->dmc + DMC_DRAM_STAT));
		dram_go(dev);
		return -ETIMEDOUT;
	}

	return 0;
}

static int aml_dmc_g12a_resume(const struct device *dev)
{
	return dram_go(dev);
}

static DEVICE_API(aml_dmc,aml_dmc_g12a_api) = {
	.suspend = aml_dmc_g12a_suspend,
	.resume = aml_dmc_g12a_resume,
};

#define AML_DMC_G12A_DEFINE(node, idle)                                                            \
	static const struct aml_dmc_g12a_config aml_dmc_g12a_config_##node = {                     \
		.dmc = DT_REG_ADDR_BY_NAME(node, dmc),                                             \
		.apb_sec = DT_REG_ADDR_BY_NAME(node, apb_sec),                                     \
		.chan_idle = idle,                                                                 \
	};                                                                                         \
	static struct aml_dmc_g12a_data aml_dmc_g12a_data_##node;                                  \
	DEVICE_DT_DEFINE(node, NULL, NULL, &aml_dmc_g12a_data_##node, &aml_dmc_g12a_config_##node, \
			 PRE_KERNEL_1, CONFIG_AML_DMC_INIT_PRIORITY, &aml_dmc_g12a_api);

DT_FOREACH_STATUS_OKAY_VARGS(amlogic_g12a_dmc, AML_DMC_G12A_DEFINE, 0x0fffffff)
DT_FOREACH_STATUS_OKAY_VARGS(amlogic_g12b_dmc, AML_DMC_G12A_DEFINE, 0xffffffff)
