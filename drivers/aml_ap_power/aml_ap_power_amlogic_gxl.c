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

#include "aml_io.h"
#include "aml_ap_power_amlogic_gx.h"

#define CFG10				0x28	/* SYS_CPU_CFG10, in the cpu block */
#define STATUS0				0x38	/* SYS_CPU_STATUS0, in the cpu block */
#define CFG10_WAKE			0x3cf0
#define STATUS0_WFI(n)			BIT(17U + (n))

#define WFI_TIMEOUT_US			100000

static int aml_ap_power_gxl_cpu_wait_idle(const struct device *dev, unsigned int cpu)
{
	const struct aml_ap_power_gx_config *cfg = dev->config;

	if (!WAIT_FOR((sys_read32(cfg->cpu + STATUS0) & STATUS0_WFI(cpu)) != 0U, WFI_TIMEOUT_US,
		      k_busy_wait(5))) {
		printk("scp: cpu%u not idle (status0 0x%08x)\n", cpu,
		       sys_read32(cfg->cpu + STATUS0));
		return -ETIMEDOUT;
	}

	return 0;
}

static int aml_ap_power_gxl_init(const struct device *dev)
{
	const struct aml_ap_power_gx_config *cfg = dev->config;

	/* lets the cores' wake requests reach the M3's NVIC; bit meanings unknown */
	aml_rmw(cfg->cpu + CFG10, 0, CFG10_WAKE);
	aml_ap_power_gx_init(dev);

	return aml_ap_power_amlogic_wake_init(dev);
}

static DEVICE_API(aml_ap_power,aml_ap_power_gxl_api) = {
	.cpu_on = aml_ap_power_gx_cpu_on,
	.cpu_off = aml_ap_power_gx_cpu_off,
	.cpu_restart = aml_ap_power_gx_cpu_restart,
	.cpu_powered = aml_ap_power_gx_cpu_powered,
	.cpus_off = aml_ap_power_gx_cpus_off,
	.cluster_off = aml_ap_power_gx_cluster_off,
	.cluster_on = aml_ap_power_gx_cluster_on,
	.boot_cpu_prepare = aml_ap_power_gx_boot_cpu_prepare,
	.cpu_wake_arm = aml_ap_power_amlogic_cpu_wake_arm,
	.cpu_wake_disarm = aml_ap_power_amlogic_cpu_wake_disarm,
	.cpus_wake_disarm = aml_ap_power_amlogic_cpus_wake_disarm,
};

#define AML_AP_POWER_GXL_DEFINE(inst)                                                              \
	BUILD_ASSERT(DT_INST_PROP_LEN(inst, amlogic_cluster_cpus) == 1, "one cluster");            \
	AML_AP_POWER_AMLOGIC_WAKE_DEFINE(inst)                                                     \
	static const struct aml_ap_power_gx_config aml_ap_power_gxl_config_##inst = {              \
		.topology = AML_AP_POWER_AMLOGIC_TOPOLOGY(inst),                                   \
		.pwr = DT_INST_REG_ADDR_BY_NAME(inst, pwr),                                        \
		.reset = DT_INST_REG_ADDR_BY_NAME(inst, reset),                                    \
		.cpu = DT_INST_REG_ADDR_BY_NAME(inst, cpu),                                        \
		.warm = DT_INST_REG_ADDR_BY_NAME(inst, warm),                                      \
		.cpu_wait_idle = aml_ap_power_gxl_cpu_wait_idle,                                   \
	};                                                                                         \
	DEVICE_DT_INST_DEFINE(inst, aml_ap_power_gxl_init, NULL,                                   \
			      AML_AP_POWER_AMLOGIC_WAKE_DATA(inst),                                \
			      &aml_ap_power_gxl_config_##inst, PRE_KERNEL_1,                       \
			      CONFIG_AML_AP_POWER_INIT_PRIORITY, &aml_ap_power_gxl_api);

DT_INST_FOREACH_STATUS_OKAY(AML_AP_POWER_GXL_DEFINE)
