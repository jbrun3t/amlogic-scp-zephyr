/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * AP power of the Amlogic GX SoCs: four Cortex-A53 in one cluster, without P-channel. Each core
 * has a power switch (AO_RTI_PWR_SYS_CPU_CNTL1), an isolation (CNTL0), memory power-down bits
 * (MEM_PD0, MEM_PD1 for core 0) and a reset (HHI_SYS_CPU_RESET_CNTL), the same on GXBB and GXL
 * (S905 and S905X datasheets, A53 power domains), and on AXG at its addresses. The core sequences
 * are those of Amlogic's GXL BL30 (0x10004a68), the same as its GXBB one (0x10003054, which leaves
 * core 0 alone) and its AXG one (which leaves core 0's MEM_PD1 alone), with the delays of its G12B
 * one. The cores restart through the BootROM, which takes its warm boot path to the PSCI mailbox
 * entry on the flag of the core in AO_SEC_GP_CFG7: CPUs 1-3 wait for it, CPU0 reads it once and
 * otherwise boots cold (GXL BootROM 2.4; on GXBB, Amlogic's BL30 and BL31 set the same flag, on
 * AXG its BL30). The BootROM sets bit n of that register as core n starts (GXL BootROM 2.4,
 * 0xd9040084; Amlogic's GXL and AXG BL30 wait for CPU0's after a suspend): a core is on once it
 * shows.
 * How a core is seen idle before its power-down differs (cpu_wait_idle of the SoC's driver).
 *
 * The cluster (L2 and SCU) stays powered, system suspend included: after a power-down of it (the
 * G12B A53 sequence, the cores held in reset for the L2 to idle), CPU0 never comes back through
 * the BootROM on GXL.
 */
#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>
#include <soc.h>

#include "aml_io.h"
#include "aml_ap_power_amlogic_gx.h"

/* AO_RTI_PWR_SYS_CPU_* (pwr) */
#define CNTL0				0x00
#define CNTL1				0x04
#define MEM_PD0				0x14
#define MEM_PD1				0x18
/* SYS_CPU_CFG7 (cpu) */
#define CFG7				0x1c

#define CNTL1_SWITCH(n)			(3U << (2U * ((n) + 1U)))
#define PD0_CORE(n)			((n) == 0U ? 0U : GENMASK(35U - 4U * (n), 32U - 4U * (n)))
#define PD1_CORE(n)			((n) == 0U ? GENMASK(3, 0) : 0U)
#define CFG7_CORE_ON(n)			BIT(16U + (n))	/* set by Amlogic's BL30 once powered */
#define CFG7_TIMER			BIT(25)		/* set: the cluster's counters run offset */
#define GP_CFG7_WARM(n)			BIT(8U + (n))
#define GP_CFG7_STARTED(n)		BIT(n)		/* set by the BootROM as the core starts */

#define START_TIMEOUT_US		100000

static bool valid(const struct device *dev, unsigned int cluster, unsigned int cpu)
{
	return cluster == 0U && cpu < aml_ap_power_cluster_cpus(dev, 0);
}

static bool core_on(const struct device *dev, unsigned int cpu)
{
	const struct aml_ap_power_gx_config *cfg = dev->config;

	return (sys_read32(cfg->pwr + CNTL1) & CNTL1_SWITCH(cpu)) == 0U;
}

bool aml_ap_power_gx_cpu_powered(const struct device *dev, unsigned int cluster, unsigned int cpu)
{
	return valid(dev, cluster, cpu) && core_on(dev, cpu);
}

int aml_ap_power_gx_cpu_on(const struct device *dev, unsigned int cluster, unsigned int cpu)
{
	const struct aml_ap_power_gx_config *cfg = dev->config;

	if (!valid(dev, cluster, cpu)) {
		return -EINVAL;
	}

	aml_rmw(cfg->reset, 0, BIT(cpu));
	aml_rmw(cfg->pwr + CNTL1, CNTL1_SWITCH(cpu), 0);
	k_busy_wait(50);
	aml_rmw(cfg->pwr + MEM_PD0, PD0_CORE(cpu), 0);
	aml_rmw(cfg->pwr + MEM_PD1, PD1_CORE(cpu), 0);
	k_busy_wait(100);
	aml_rmw(cfg->pwr + CNTL0, BIT(cpu), 0);
	k_busy_wait(10);
	/* CPU0 reads its warm flag once, right out of reset: set it first */
	aml_rmw(cfg->warm, GP_CFG7_STARTED(cpu), GP_CFG7_WARM(cpu));
	aml_rmw(cfg->reset, BIT(cpu), 0);
	aml_rmw(cfg->cpu + CFG7, 0, CFG7_CORE_ON(cpu));

	if (!WAIT_FOR((sys_read32(cfg->warm) & GP_CFG7_STARTED(cpu)) != 0U, START_TIMEOUT_US,
		      k_busy_wait(10))) {
		printk("scp: cpu%u did not start (gp_cfg7 0x%08x)\n", cpu, sys_read32(cfg->warm));
		return -ETIMEDOUT;
	}

	return 0;
}

static void core_force_off(const struct device *dev, unsigned int cpu)
{
	const struct aml_ap_power_gx_config *cfg = dev->config;

	aml_rmw(cfg->cpu + CFG7, CFG7_CORE_ON(cpu), 0);
	aml_rmw(cfg->pwr + CNTL0, 0, BIT(cpu));
	k_busy_wait(5);
	aml_rmw(cfg->reset, 0, BIT(cpu));
	k_busy_wait(10);
	aml_rmw(cfg->pwr + CNTL1, 0, CNTL1_SWITCH(cpu));
	k_busy_wait(50);
	aml_rmw(cfg->pwr + MEM_PD0, 0, PD0_CORE(cpu));
	aml_rmw(cfg->pwr + MEM_PD1, 0, PD1_CORE(cpu));
	aml_rmw(cfg->warm, GP_CFG7_WARM(cpu), 0);
}

int aml_ap_power_gx_cpu_off(const struct device *dev, unsigned int cluster, unsigned int cpu)
{
	const struct aml_ap_power_gx_config *cfg = dev->config;
	int ret;

	if (!valid(dev, cluster, cpu)) {
		return -EINVAL;
	}
	ret = cfg->cpu_wait_idle(dev, cpu);
	if (ret != 0) {
		return ret;
	}
	core_force_off(dev, cpu);

	return 0;
}

int aml_ap_power_gx_cpu_restart(const struct device *dev, unsigned int cluster, unsigned int cpu)
{
	if (!valid(dev, cluster, cpu)) {
		return -EINVAL;
	}
	core_force_off(dev, cpu);

	return aml_ap_power_gx_cpu_on(dev, cluster, cpu);
}

/*
 * At PSCI SYSTEM_OFF the cores still on are parked in WFI without preparing for power-down: their
 * state is lost anyway. On GXBB, where BL31 never powers CPU0 down, CPU0 is always one of them.
 */
void aml_ap_power_gx_cpus_off(const struct device *dev)
{
	for (unsigned int cpu = 0; cpu < aml_ap_power_cluster_cpus(dev, 0); cpu++) {
		if (core_on(dev, cpu)) {
			core_force_off(dev, cpu);
		}
	}
}

int aml_ap_power_gx_cluster_off(const struct device *dev, unsigned int cluster)
{
	ARG_UNUSED(dev);

	return cluster == 0U ? 0 : -EINVAL;
}

int aml_ap_power_gx_cluster_on(const struct device *dev, unsigned int cluster)
{
	ARG_UNUSED(dev);

	return cluster == 0U ? 0 : -EINVAL;
}

/* sys_reboot() stops the system clock before the SoC reset: time with ISA timer E (1 MHz) */
static void timer_e_delay_us(uint32_t us)
{
	uint32_t start = sys_read32(ISA_TIMERE);

	while (sys_read32(ISA_TIMERE) - start < us) {
	}
}

/*
 * Give CPU0 power back, held in reset, for the BootROM after a watchdog reset: the core power
 * controls are AO registers, which that reset leaves as they are.
 */
void aml_ap_power_gx_boot_cpu_prepare(const struct device *dev)
{
	const struct aml_ap_power_gx_config *cfg = dev->config;

	aml_rmw(cfg->reset, 0, BIT(0));
	aml_rmw(cfg->pwr + CNTL1, CNTL1_SWITCH(0), 0);
	timer_e_delay_us(50);
	/* its memories: without them the S805X BootROM stops after its first console output */
	aml_rmw(cfg->pwr + MEM_PD1, GENMASK(3, 0), 0);
	timer_e_delay_us(100);
	aml_rmw(cfg->pwr + CNTL0, BIT(0), 0);
	aml_rmw(cfg->warm, GP_CFG7_WARM(0), 0);
}

int aml_ap_power_gx_init(const struct device *dev)
{
	const struct aml_ap_power_gx_config *cfg = dev->config;

	/* the cluster stays on: this is the one clear */
	aml_rmw(cfg->cpu + CFG7, CFG7_TIMER, 0);

	return 0;
}
