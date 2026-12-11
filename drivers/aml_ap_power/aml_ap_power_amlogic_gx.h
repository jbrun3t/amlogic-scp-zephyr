/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * AP power shared by the GX drivers (aml_ap_power_amlogic_gx.c), and what each SoC adds.
 */
#ifndef ZEPHYR_DRIVERS_AML_AP_POWER_AML_AP_POWER_AMLOGIC_GX_H_
#define ZEPHYR_DRIVERS_AML_AP_POWER_AML_AP_POWER_AMLOGIC_GX_H_

#include <stdbool.h>
#include <zephyr/device.h>

#include "aml_ap_power_amlogic.h"

struct aml_ap_power_gx_config {
	struct aml_ap_power_topology topology;
	/* AO_RTI_PWR_SYS_CPU_* */
	mm_reg_t pwr;
	/* HHI_SYS_CPU_RESET_CNTL */
	mm_reg_t reset;
	/* SYS_CPU_*, from SYS_CPU_CFG0 */
	mm_reg_t cpu;
	/* AO_SEC_GP_CFG7 */
	mm_reg_t warm;
	/* Wait for a core to idle before its power-down; 0 or -errno to leave it on. */
	int (*cpu_wait_idle)(const struct device *dev, unsigned int cpu);
};

int aml_ap_power_gx_init(const struct device *dev);

/* AP power API operations */
int aml_ap_power_gx_cpu_on(const struct device *dev, unsigned int cluster, unsigned int cpu);
int aml_ap_power_gx_cpu_off(const struct device *dev, unsigned int cluster, unsigned int cpu);
int aml_ap_power_gx_cpu_restart(const struct device *dev, unsigned int cluster, unsigned int cpu);
bool aml_ap_power_gx_cpu_powered(const struct device *dev, unsigned int cluster, unsigned int cpu);
void aml_ap_power_gx_cpus_off(const struct device *dev);
int aml_ap_power_gx_cluster_off(const struct device *dev, unsigned int cluster);
int aml_ap_power_gx_cluster_on(const struct device *dev, unsigned int cluster);
void aml_ap_power_gx_boot_cpu_prepare(const struct device *dev);

#endif /* ZEPHYR_DRIVERS_AML_AP_POWER_AML_AP_POWER_AMLOGIC_GX_H_ */
