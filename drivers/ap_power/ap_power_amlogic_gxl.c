/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * GXL: a core powers down once SYS_CPU_STATUS0 bit 17 + n shows it in WFI.
 */
#define DT_DRV_COMPAT amlogic_gxl_ap_power

#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

#include "ap_power_amlogic_gx.h"

#define STATUS0				0x38	/* SYS_CPU_STATUS0, in the cpu block */
#define STATUS0_WFI(n)			BIT(17U + (n))

#define WFI_TIMEOUT_US			100000

static int ap_power_gxl_cpu_wait_idle(const struct device *dev, unsigned int cpu)
{
	const struct ap_power_gx_config *cfg = dev->config;

	if (!WAIT_FOR((sys_read32(cfg->cpu + STATUS0) & STATUS0_WFI(cpu)) != 0U, WFI_TIMEOUT_US,
		      k_busy_wait(5))) {
		printk("scp: cpu%u not idle (status0 0x%08x)\n", cpu,
		       sys_read32(cfg->cpu + STATUS0));
		return -ETIMEDOUT;
	}

	return 0;
}

static DEVICE_API(ap_power, ap_power_gxl_api) = {
	.cpu_on = ap_power_gx_cpu_on,
	.cpu_off = ap_power_gx_cpu_off,
	.cpu_restart = ap_power_gx_cpu_restart,
	.cpu_powered = ap_power_gx_cpu_powered,
	.cpus_off = ap_power_gx_cpus_off,
	.cluster_off = ap_power_gx_cluster_off,
	.cluster_on = ap_power_gx_cluster_on,
	.boot_cpu_prepare = ap_power_gx_boot_cpu_prepare,
};

#define AP_POWER_GXL_DEFINE(inst)                                                                  \
	BUILD_ASSERT(DT_INST_PROP_LEN(inst, amlogic_cluster_cpus) == 1, "one cluster");            \
	static const struct ap_power_gx_config ap_power_gxl_config_##inst = {                      \
		.topology = AP_POWER_AMLOGIC_TOPOLOGY(inst),                                       \
		.pwr = DT_INST_REG_ADDR_BY_NAME(inst, pwr),                                        \
		.reset = DT_INST_REG_ADDR_BY_NAME(inst, reset),                                    \
		.cpu = DT_INST_REG_ADDR_BY_NAME(inst, cpu),                                        \
		.warm = DT_INST_REG_ADDR_BY_NAME(inst, warm),                                      \
		.cpu_wait_idle = ap_power_gxl_cpu_wait_idle,                                       \
	};                                                                                         \
	DEVICE_DT_INST_DEFINE(inst, NULL, NULL, NULL, &ap_power_gxl_config_##inst, PRE_KERNEL_1,   \
			      CONFIG_AP_POWER_INIT_PRIORITY, &ap_power_gxl_api);

DT_INST_FOREACH_STATUS_OKAY(AP_POWER_GXL_DEFINE)
