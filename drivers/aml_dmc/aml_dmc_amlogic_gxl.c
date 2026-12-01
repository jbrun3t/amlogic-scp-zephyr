/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * DRAM self-refresh in system suspend, through the GXL DMC (S905X datasheet, DMC and PCTL
 * registers), which AXG shares: the DMC stops taking requests, then its PCTL puts the DRAM to sleep
 * (self-refresh) and wakes it. The DDR PLL and PHY keep running.
 */
#define DT_DRV_COMPAT amlogic_gxl_dmc

#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/drivers/aml_dmc.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

/* DMC_REQ_CTRL (dmc): request enable of each port */
#define DMC_REQ_CTRL		0x000
/* DMC_DRAM_* (dram) */
#define DMC_DRAM_SCTL		0x004
#define SCTL_SLEEP		3
#define SCTL_WAKEUP		4
#define DMC_DRAM_STAT		0x120
#define STAT_IDLE		GENMASK(14, 12)	/* DMC to PCTL interface, DPU, DCU idle */
#define STAT_STATE		GENMASK(2, 0)
#define STATE_ACCESS		3
#define STATE_LOW_POWER		5

#define DMC_TIMEOUT_US		100000

struct aml_dmc_gxl_config {
	mm_reg_t dmc;
	mm_reg_t dram;
};

struct aml_dmc_gxl_data {
	uint32_t req_ctrl;
};

static uint32_t dram_state(const struct aml_dmc_gxl_config *cfg)
{
	return FIELD_GET(STAT_STATE, sys_read32(cfg->dram + DMC_DRAM_STAT));
}

static int dram_wakeup(const struct device *dev)
{
	const struct aml_dmc_gxl_config *cfg = dev->config;
	struct aml_dmc_gxl_data *data = dev->data;

	sys_write32(SCTL_WAKEUP, cfg->dram + DMC_DRAM_SCTL);
	if (!WAIT_FOR(dram_state(cfg) == STATE_ACCESS, DMC_TIMEOUT_US, k_busy_wait(1))) {
		printk("scp: dram: stat 0x%08x\n", sys_read32(cfg->dram + DMC_DRAM_STAT));
		return -ETIMEDOUT;
	}
	sys_write32(data->req_ctrl, cfg->dmc + DMC_REQ_CTRL);

	return 0;
}

static int aml_dmc_gxl_suspend(const struct device *dev)
{
	const struct aml_dmc_gxl_config *cfg = dev->config;
	struct aml_dmc_gxl_data *data = dev->data;

	data->req_ctrl = sys_read32(cfg->dmc + DMC_REQ_CTRL);
	sys_write32(0, cfg->dmc + DMC_REQ_CTRL);
	if (!WAIT_FOR((sys_read32(cfg->dram + DMC_DRAM_STAT) & STAT_IDLE) == STAT_IDLE,
		      DMC_TIMEOUT_US, k_busy_wait(1))) {
		printk("scp: dram: busy, stat 0x%08x\n", sys_read32(cfg->dram + DMC_DRAM_STAT));
		sys_write32(data->req_ctrl, cfg->dmc + DMC_REQ_CTRL);
		return -EBUSY;
	}

	sys_write32(SCTL_SLEEP, cfg->dram + DMC_DRAM_SCTL);
	if (!WAIT_FOR(dram_state(cfg) == STATE_LOW_POWER, DMC_TIMEOUT_US, k_busy_wait(1))) {
		printk("scp: dram: stat 0x%08x\n", sys_read32(cfg->dram + DMC_DRAM_STAT));
		dram_wakeup(dev);
		return -ETIMEDOUT;
	}

	return 0;
}

static int aml_dmc_gxl_resume(const struct device *dev)
{
	return dram_wakeup(dev);
}

static DEVICE_API(aml_dmc,aml_dmc_gxl_api) = {
	.suspend = aml_dmc_gxl_suspend,
	.resume = aml_dmc_gxl_resume,
};

#define AML_DMC_GXL_DEFINE(inst)                                                                   \
	static const struct aml_dmc_gxl_config aml_dmc_gxl_config_##inst = {                       \
		.dmc = DT_INST_REG_ADDR_BY_NAME(inst, dmc),                                        \
		.dram = DT_INST_REG_ADDR_BY_NAME(inst, dram),                                      \
	};                                                                                         \
	static struct aml_dmc_gxl_data aml_dmc_gxl_data_##inst;                                    \
	DEVICE_DT_INST_DEFINE(inst, NULL, NULL, &aml_dmc_gxl_data_##inst,                          \
			      &aml_dmc_gxl_config_##inst, PRE_KERNEL_1,                            \
			      CONFIG_AML_DMC_INIT_PRIORITY, &aml_dmc_gxl_api);

DT_INST_FOREACH_STATUS_OKAY(AML_DMC_GXL_DEFINE)
