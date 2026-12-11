/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * G12A: one cluster of four Cortex-A53, without P-channel. Each core has a power switch
 * (AO_RTI_PWR_SYS_CPU_CNTL1), an isolation (CNTL0), memory power-down bits (MEM_PD0, cores 1-3)
 * and a reset (HHI_SYS_CPU_RESET_CNTL); the cluster has a power control (CNTL1 bit 1), an
 * isolation (CNTL0 bit 4), a reset (0xff64e044 [15:0]) and memory power-down bits (MEM_PD0
 * [17:0], MEM_PD1 [4:0]). The sequences are the G12A paths of Amlogic's BL30 for G12A and SM1
 * (g12a_v1.1.3390): core on 0x100039ca, core off 0x10003a68, cluster on 0x10004d2a, cluster off
 * 0x10004e76.
 *
 * That BL30 reads no status back on G12A: it powers a core down 50 us after acknowledging the
 * request (0x10003b0a), and CPU0 only with the cluster, which it restarts from reset with it.
 * The cores restart through the BootROM, which takes its warm boot path to the PSCI mailbox entry
 * on the flag of the core in AO_SEC_GP_CFG7.
 *
 * Two steps depart from that BL30, for CPU0 to come back from system suspend: a core's warm flag
 * is set before its reset release, as the BootROM reads it as the core leaves reset; and the cores
 * stay in reset across a cluster power-up, which would otherwise start CPU0 on the BootROM before
 * its warm flag.
 */
#define DT_DRV_COMPAT amlogic_g12a_ap_power

#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

#include "aml_io.h"
#include "aml_ap_power_amlogic.h"

/* AO_RTI_PWR_SYS_CPU_* (pwr) */
#define CNTL0				0x00
#define CNTL1				0x04
#define MEM_PD0				0x14
#define MEM_PD1				0x18
/* SYS_CPU_CFG7 (cpu, from SYS_CPU_CFG0) */
#define CFG7				0x1c

#define CNTL1_SWITCH(n)			(3U << (2U * ((n) + 1U)))
#define CNTL1_CLUSTER			BIT(1)		/* meaning unknown, cleared with the cluster */
#define CNTL0_CLUSTER_ISO		BIT(4)
#define PD0_CORE(n)			((n) == 0U ? 0U : GENMASK(35U - 4U * (n), 32U - 4U * (n)))
#define PD0_CLUSTER			GENMASK(17, 0)
#define PD1_CLUSTER			GENMASK(4, 0)
#define CLUSTER_RESET_N_ALL		GENMASK(15, 0)
#define CFG7_CORE_ON(n)			BIT(16U + (n))	/* set by Amlogic's BL30 once powered */
#define CFG7_TIMER			BIT(25)		/* set: the cluster's counters run offset */
#define GP_CFG7_WARM(n)			BIT(8U + (n))

/* From the acknowledge to the power-down: the core reaches WFI meanwhile */
#define OFF_DELAY_US			50

struct aml_ap_power_g12a_config {
	struct aml_ap_power_topology topology;
	mm_reg_t pwr;
	/* HHI_SYS_CPU_RESET_CNTL */
	mm_reg_t reset;
	mm_reg_t cpu;
	/* AO_SEC_GP_CFG7 */
	mm_reg_t warm;
	/* Amlogic name unknown */
	mm_reg_t cluster_reset;
};

static bool valid(const struct device *dev, unsigned int cluster, unsigned int cpu)
{
	return cluster == 0U && cpu < aml_ap_power_cluster_cpus(dev, 0);
}

/* The switch as last set: nothing reports the core's power */
static bool core_on(const struct device *dev, unsigned int cpu)
{
	const struct aml_ap_power_g12a_config *cfg = dev->config;

	return (sys_read32(cfg->pwr + CNTL1) & CNTL1_SWITCH(cpu)) == 0U;
}

static bool aml_ap_power_g12a_cpu_powered(const struct device *dev, unsigned int cluster,
					  unsigned int cpu)
{
	return valid(dev, cluster, cpu) && core_on(dev, cpu);
}

static int aml_ap_power_g12a_cpu_on(const struct device *dev, unsigned int cluster,
				    unsigned int cpu)
{
	const struct aml_ap_power_g12a_config *cfg = dev->config;

	if (!valid(dev, cluster, cpu)) {
		return -EINVAL;
	}

	aml_rmw(cfg->reset, 0, BIT(cpu));
	aml_rmw(cfg->pwr + CNTL1, CNTL1_SWITCH(cpu), 0);
	aml_rmw(cfg->pwr + MEM_PD0, PD0_CORE(cpu), 0);
	aml_rmw(cfg->pwr + CNTL0, BIT(cpu), 0);
	k_busy_wait(5);
	aml_rmw(cfg->warm, 0, GP_CFG7_WARM(cpu));
	aml_rmw(cfg->reset, BIT(cpu), 0);
	aml_rmw(cfg->cpu + CFG7, 0, CFG7_CORE_ON(cpu));

	return 0;
}

/* Cores 1-3; CPU0 goes down with the cluster */
static void core_off(const struct device *dev, unsigned int cpu)
{
	const struct aml_ap_power_g12a_config *cfg = dev->config;

	if (cpu == 0U) {
		return;
	}

	aml_rmw(cfg->cpu + CFG7, CFG7_CORE_ON(cpu), 0);
	aml_rmw(cfg->pwr + CNTL0, 0, BIT(cpu));
	aml_rmw(cfg->reset, 0, BIT(cpu));
	aml_rmw(cfg->pwr + CNTL1, 0, CNTL1_SWITCH(cpu));
	aml_rmw(cfg->pwr + MEM_PD0, 0, PD0_CORE(cpu));
	aml_rmw(cfg->warm, GP_CFG7_WARM(cpu), 0);
}

static int aml_ap_power_g12a_cpu_off(const struct device *dev, unsigned int cluster,
				     unsigned int cpu)
{
	if (!valid(dev, cluster, cpu)) {
		return -EINVAL;
	}
	k_busy_wait(OFF_DELAY_US);
	core_off(dev, cpu);

	return 0;
}

static int aml_ap_power_g12a_cpu_restart(const struct device *dev, unsigned int cluster,
					 unsigned int cpu)
{
	if (!valid(dev, cluster, cpu)) {
		return -EINVAL;
	}
	core_off(dev, cpu);

	return aml_ap_power_g12a_cpu_on(dev, cluster, cpu);
}

/*
 * At PSCI SYSTEM_OFF the cores are parked in WFI without preparing for power-down: their state
 * is lost anyway. CPU0 stays powered, in WFI: it only goes down with the cluster, which power-off
 * leaves up.
 */
static void aml_ap_power_g12a_cpus_off(const struct device *dev)
{
	for (unsigned int cpu = 1U; cpu < aml_ap_power_cluster_cpus(dev, 0); cpu++) {
		if (core_on(dev, cpu)) {
			core_off(dev, cpu);
		}
	}
}

/*
 * Amlogic's BL30 also clears HHI_SYS_CPU_CLK_CNTL0 here; that clock is the clock controller's
 * (AMLOGIC_G12A_CLKID_CPU).
 */
static int aml_ap_power_g12a_cluster_off(const struct device *dev, unsigned int cluster)
{
	const struct aml_ap_power_g12a_config *cfg = dev->config;

	if (cluster != 0U) {
		return -EINVAL;
	}

	aml_rmw(cfg->pwr + CNTL1, CNTL1_CLUSTER, 0);
	aml_rmw(cfg->cluster_reset, CLUSTER_RESET_N_ALL, 0);
	aml_rmw(cfg->pwr + CNTL0, 0, CNTL0_CLUSTER_ISO);
	k_busy_wait(10);
	aml_rmw(cfg->pwr + MEM_PD0, 0, PD0_CLUSTER);
	aml_rmw(cfg->pwr + MEM_PD1, 0, PD1_CLUSTER);

	return 0;
}

static int aml_ap_power_g12a_cluster_on(const struct device *dev, unsigned int cluster)
{
	const struct aml_ap_power_g12a_config *cfg = dev->config;

	if (cluster != 0U) {
		return -EINVAL;
	}

	/* the cores stay in reset until their cpu_on */
	aml_rmw(cfg->reset, 0, GENMASK(aml_ap_power_cluster_cpus(dev, 0) - 1U, 0));
	aml_rmw(cfg->pwr + MEM_PD0, PD0_CLUSTER, 0);
	aml_rmw(cfg->pwr + MEM_PD1, PD1_CLUSTER, 0);
	k_busy_wait(10);
	aml_rmw(cfg->pwr + CNTL1, CNTL1_CLUSTER, 0);
	aml_rmw(cfg->cluster_reset, CLUSTER_RESET_N_ALL, 0);
	k_busy_wait(5);
	aml_rmw(cfg->pwr + CNTL0, CNTL0_CLUSTER_ISO, 0);
	aml_rmw(cfg->pwr + CNTL1, 0, CNTL1_CLUSTER);
	aml_rmw(cfg->cluster_reset, 0, CLUSTER_RESET_N_ALL);
	/* cleared at each power-on: nothing shows it survives the cluster being off */
	aml_rmw(cfg->cpu + CFG7, CFG7_TIMER, 0);

	return 0;
}

static int aml_ap_power_g12a_init(const struct device *dev)
{
	const struct aml_ap_power_g12a_config *cfg = dev->config;

	/* the cluster is on at start, without a cluster_on */
	aml_rmw(cfg->cpu + CFG7, CFG7_TIMER, 0);

	return 0;
}

static DEVICE_API(aml_ap_power,aml_ap_power_g12a_api) = {
	.cpu_on = aml_ap_power_g12a_cpu_on,
	.cpu_off = aml_ap_power_g12a_cpu_off,
	.cpu_restart = aml_ap_power_g12a_cpu_restart,
	.cpu_powered = aml_ap_power_g12a_cpu_powered,
	.cpus_off = aml_ap_power_g12a_cpus_off,
	.cluster_off = aml_ap_power_g12a_cluster_off,
	.cluster_on = aml_ap_power_g12a_cluster_on,
};

#define AML_AP_POWER_G12A_DEFINE(inst)                                                             \
	BUILD_ASSERT(DT_INST_PROP_LEN(inst, amlogic_cluster_cpus) == 1, "one cluster");            \
	static const struct aml_ap_power_g12a_config aml_ap_power_g12a_config_##inst = {           \
		.topology = AML_AP_POWER_AMLOGIC_TOPOLOGY(inst),                                   \
		.pwr = DT_INST_REG_ADDR_BY_NAME(inst, pwr),                                        \
		.reset = DT_INST_REG_ADDR_BY_NAME(inst, reset),                                    \
		.cpu = DT_INST_REG_ADDR_BY_NAME(inst, cpu),                                        \
		.warm = DT_INST_REG_ADDR_BY_NAME(inst, warm),                                      \
		.cluster_reset = DT_INST_REG_ADDR_BY_NAME(inst, cluster_reset),                    \
	};                                                                                         \
	DEVICE_DT_INST_DEFINE(inst, aml_ap_power_g12a_init, NULL, NULL,                            \
			      &aml_ap_power_g12a_config_##inst, PRE_KERNEL_1,                      \
			      CONFIG_AML_AP_POWER_INIT_PRIORITY, &aml_ap_power_g12a_api);

DT_INST_FOREACH_STATUS_OKAY(AML_AP_POWER_G12A_DEFINE)
