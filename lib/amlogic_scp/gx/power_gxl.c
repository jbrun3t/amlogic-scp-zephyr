/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * GXL: four Cortex-A53 in one cluster, without P-channel. Each core has a power switch
 * (AO_RTI_PWR_SYS_CPU_CNTL1), an isolation (CNTL0), memory power-down bits (MEM_PD0, MEM_PD1 for
 * core 0) and a reset (HHI_SYS_CPU_RESET_CNTL); SYS_CPU_STATUS0 bit 17 + n is set while core n is
 * in WFI. The core sequences are those of Amlogic's GXL BL30 (0x10004a68), with the delays of its
 * G12B one. The cores restart through the BootROM, which takes its warm boot path to the PSCI
 * mailbox entry on the flag of the core in AO_SEC_GP_CFG7: CPUs 1-3 wait for it, CPU0 reads it
 * once and otherwise boots cold.
 *
 * The cluster (L2 and SCU) stays powered, system suspend included: after a power-down of it (the
 * G12B A53 sequence, the cores held in reset for the L2 to idle), CPU0 never comes back through
 * the BootROM.
 */
#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

#include "aml_io.h"
#include "aml_power.h"

#define GXL_CPUS			4

#define AO_RTI_PWR_SYS_CPU_CNTL0	0xc81000e0
#define AO_RTI_PWR_SYS_CPU_CNTL1	0xc81000e4
#define AO_RTI_PWR_SYS_CPU_MEM_PD0	0xc81000f4
#define AO_RTI_PWR_SYS_CPU_MEM_PD1	0xc81000f8
#define AO_SEC_GP_CFG7			0xc810025c
#define HHI_SYS_CPU_RESET_CNTL		0xc883c160
#define SYS_CPU_CFG7			0xc8834664
#define SYS_CPU_STATUS0			0xc8834680

#define CNTL1_SWITCH(n)			(3U << (2U * ((n) + 1U)))
#define PD0_CORE(n)			((n) == 0U ? 0U : GENMASK(35U - 4U * (n), 32U - 4U * (n)))
#define PD1_CORE(n)			((n) == 0U ? GENMASK(3, 0) : 0U)
#define CFG7_CORE_ON(n)			BIT(16U + (n))	/* set by Amlogic's BL30 once powered */
#define GP_CFG7_WARM(n)			BIT(8U + (n))
#define STATUS0_WFI(n)			BIT(17U + (n))

#define WFI_TIMEOUT_US			100000

static bool core_on(unsigned int cpu)
{
	return (sys_read32(AO_RTI_PWR_SYS_CPU_CNTL1) & CNTL1_SWITCH(cpu)) == 0U;
}

bool aml_cpu_powered(unsigned int cluster, unsigned int cpu)
{
	return cluster == 0U && cpu < GXL_CPUS && core_on(cpu);
}

int aml_cpu_on(unsigned int cluster, unsigned int cpu)
{
	if (cluster != 0U || cpu >= GXL_CPUS) {
		return -EINVAL;
	}

	aml_rmw(HHI_SYS_CPU_RESET_CNTL, 0, BIT(cpu));
	aml_rmw(AO_RTI_PWR_SYS_CPU_CNTL1, CNTL1_SWITCH(cpu), 0);
	k_busy_wait(50);
	aml_rmw(AO_RTI_PWR_SYS_CPU_MEM_PD0, PD0_CORE(cpu), 0);
	aml_rmw(AO_RTI_PWR_SYS_CPU_MEM_PD1, PD1_CORE(cpu), 0);
	k_busy_wait(100);
	aml_rmw(AO_RTI_PWR_SYS_CPU_CNTL0, BIT(cpu), 0);
	k_busy_wait(10);
	/* CPU0 reads its warm flag once, right out of reset: set it first */
	aml_rmw(AO_SEC_GP_CFG7, 0, GP_CFG7_WARM(cpu));
	aml_rmw(HHI_SYS_CPU_RESET_CNTL, BIT(cpu), 0);
	aml_rmw(SYS_CPU_CFG7, 0, CFG7_CORE_ON(cpu));

	return 0;
}

static void core_force_off(unsigned int cpu)
{
	aml_rmw(SYS_CPU_CFG7, CFG7_CORE_ON(cpu), 0);
	aml_rmw(AO_RTI_PWR_SYS_CPU_CNTL0, 0, BIT(cpu));
	k_busy_wait(5);
	aml_rmw(HHI_SYS_CPU_RESET_CNTL, 0, BIT(cpu));
	k_busy_wait(10);
	aml_rmw(AO_RTI_PWR_SYS_CPU_CNTL1, 0, CNTL1_SWITCH(cpu));
	k_busy_wait(50);
	aml_rmw(AO_RTI_PWR_SYS_CPU_MEM_PD0, 0, PD0_CORE(cpu));
	aml_rmw(AO_RTI_PWR_SYS_CPU_MEM_PD1, 0, PD1_CORE(cpu));
	aml_rmw(AO_SEC_GP_CFG7, GP_CFG7_WARM(cpu), 0);
}

int aml_cpu_off(unsigned int cluster, unsigned int cpu)
{
	if (cluster != 0U || cpu >= GXL_CPUS) {
		return -EINVAL;
	}
	if (!WAIT_FOR((sys_read32(SYS_CPU_STATUS0) & STATUS0_WFI(cpu)) != 0U, WFI_TIMEOUT_US,
		      k_busy_wait(5))) {
		printk("scp: cpu%u not idle (status0 0x%08x)\n", cpu, sys_read32(SYS_CPU_STATUS0));
		return -ETIMEDOUT;
	}
	core_force_off(cpu);

	return 0;
}

int aml_cpu_restart(unsigned int cluster, unsigned int cpu)
{
	if (cluster != 0U || cpu >= GXL_CPUS) {
		return -EINVAL;
	}
	core_force_off(cpu);

	return aml_cpu_on(cluster, cpu);
}

/*
 * At PSCI SYSTEM_OFF the cores are parked in WFI without preparing for power-down: their state
 * is lost anyway. CPU0, which BL31 never powers down, goes too.
 */
void aml_cpus_off(void)
{
	for (unsigned int cpu = 0; cpu < GXL_CPUS; cpu++) {
		if (core_on(cpu)) {
			core_force_off(cpu);
		}
	}
}

int aml_cluster_off(unsigned int cluster)
{
	return cluster == 0U ? 0 : -EINVAL;
}

int aml_cluster_on(unsigned int cluster)
{
	return cluster == 0U ? 0 : -EINVAL;
}
