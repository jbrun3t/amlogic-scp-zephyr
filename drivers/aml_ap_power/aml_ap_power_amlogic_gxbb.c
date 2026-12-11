/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * GXBB and AXG: before a core powers down, wait as Amlogic's GXBB BL30 does (0x1000314c) for BL31
 * to clear the word at +8 of the core's PSCI mailbox entry, at most 5 ms, then 1 ms, and power it
 * down whether or not it came. Amlogic's AXG BL30 waits for the same word without a limit, then
 * 50 us. BL31 sets the word before its CPU_OFF request, the vendor one clears it once the core is
 * about to idle; mainline TF-A does too on AXG, never on GXBB, where the wait always lasts 5 ms.
 */
#define DT_DRV_COMPAT amlogic_gxbb_ap_power

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/sys_io.h>

#include "aml_ap_power_amlogic_gx.h"

#define PSCI_MAILBOX_WFI(n)		(8U + 16U * (n))	/* in the psci-mailbox block */
#define WFI_POLL_US			5
#define WFI_POLLS			1000
#define WFI_SETTLE_US			1000

struct aml_ap_power_gxbb_config {
	/* first: the shared code takes it as its config */
	struct aml_ap_power_gx_config gx;
	/* PSCI mailbox entries of the cores, in the AP SRAM (secure alias) */
	mm_reg_t psci_mailbox;
};

static int aml_ap_power_gxbb_cpu_wait_idle(const struct device *dev, unsigned int cpu)
{
	const struct aml_ap_power_gxbb_config *cfg = dev->config;

	for (int i = 0; i < WFI_POLLS && sys_read32(cfg->psci_mailbox + PSCI_MAILBOX_WFI(cpu)) != 0U;
	     i++) {
		k_busy_wait(WFI_POLL_US);
	}
	k_busy_wait(WFI_SETTLE_US);

	return 0;
}

static DEVICE_API(aml_ap_power,aml_ap_power_gxbb_api) = {
	.cpu_on = aml_ap_power_gx_cpu_on,
	.cpu_off = aml_ap_power_gx_cpu_off,
	.cpu_restart = aml_ap_power_gx_cpu_restart,
	.cpu_powered = aml_ap_power_gx_cpu_powered,
	.cpus_off = aml_ap_power_gx_cpus_off,
	.cluster_off = aml_ap_power_gx_cluster_off,
	.cluster_on = aml_ap_power_gx_cluster_on,
	.boot_cpu_prepare = aml_ap_power_gx_boot_cpu_prepare,
};

#define AML_AP_POWER_GXBB_DEFINE(inst)                                                             \
	BUILD_ASSERT(DT_INST_PROP_LEN(inst, amlogic_cluster_cpus) == 1, "one cluster");            \
	static const struct aml_ap_power_gxbb_config aml_ap_power_gxbb_config_##inst = {           \
		.gx = {                                                                            \
			.topology = AML_AP_POWER_AMLOGIC_TOPOLOGY(inst),                           \
			.pwr = DT_INST_REG_ADDR_BY_NAME(inst, pwr),                                \
			.reset = DT_INST_REG_ADDR_BY_NAME(inst, reset),                            \
			.cpu = DT_INST_REG_ADDR_BY_NAME(inst, cpu),                                \
			.warm = DT_INST_REG_ADDR_BY_NAME(inst, warm),                              \
			.cpu_wait_idle = aml_ap_power_gxbb_cpu_wait_idle,                          \
		},                                                                                 \
		.psci_mailbox = DT_INST_REG_ADDR_BY_NAME(inst, psci_mailbox),                      \
	};                                                                                         \
	DEVICE_DT_INST_DEFINE(inst, aml_ap_power_gx_init, NULL, NULL,                              \
			      &aml_ap_power_gxbb_config_##inst, PRE_KERNEL_1,                      \
			      CONFIG_AML_AP_POWER_INIT_PRIORITY, &aml_ap_power_gxbb_api);

DT_INST_FOREACH_STATUS_OKAY(AML_AP_POWER_GXBB_DEFINE)
