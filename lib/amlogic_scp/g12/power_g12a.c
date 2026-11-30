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
 */
#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>

#include "aml_io.h"
#include "aml_power.h"

#define AO_RTI_PWR_SYS_CPU_CNTL0	0xff8000e0
#define AO_RTI_PWR_SYS_CPU_CNTL1	0xff8000e4
#define AO_RTI_PWR_SYS_CPU_MEM_PD0	0xff8000f4
#define AO_RTI_PWR_SYS_CPU_MEM_PD1	0xff8000f8
#define AO_SEC_GP_CFG7			0xff80025c
#define HHI_SYS_CPU_RESET_CNTL		0xff63c160
#define SYS_CPU_CFG7			0xff634664
#define CLUSTER_RESET_N			0xff64e044	/* Amlogic name unknown */

#define CNTL1_SWITCH(n)			(3U << (2U * ((n) + 1U)))
#define CNTL1_CLUSTER			BIT(1)		/* meaning unknown, cleared with the cluster */
#define CNTL0_CLUSTER_ISO		BIT(4)
#define PD0_CORE(n)			((n) == 0U ? 0U : GENMASK(35U - 4U * (n), 32U - 4U * (n)))
#define PD0_CLUSTER			GENMASK(17, 0)
#define PD1_CLUSTER			GENMASK(4, 0)
#define CLUSTER_RESET_N_ALL		GENMASK(15, 0)
#define CFG7_CORE_ON(n)			BIT(16U + (n))	/* set by Amlogic's BL30 once powered */
#define GP_CFG7_WARM(n)			BIT(8U + (n))

/* From the acknowledge to the power-down: the core reaches WFI meanwhile */
#define OFF_DELAY_US			50

static bool valid(unsigned int cluster, unsigned int cpu)
{
	return cluster == 0U && cpu < aml_cluster_cpus(0);
}

/* The switch as last set: nothing reports the core's power */
static bool core_on(unsigned int cpu)
{
	return (sys_read32(AO_RTI_PWR_SYS_CPU_CNTL1) & CNTL1_SWITCH(cpu)) == 0U;
}

bool aml_cpu_powered(unsigned int cluster, unsigned int cpu)
{
	return valid(cluster, cpu) && core_on(cpu);
}

int aml_cpu_on(unsigned int cluster, unsigned int cpu)
{
	if (!valid(cluster, cpu)) {
		return -EINVAL;
	}

	aml_rmw(HHI_SYS_CPU_RESET_CNTL, 0, BIT(cpu));
	aml_rmw(AO_RTI_PWR_SYS_CPU_CNTL1, CNTL1_SWITCH(cpu), 0);
	aml_rmw(AO_RTI_PWR_SYS_CPU_MEM_PD0, PD0_CORE(cpu), 0);
	aml_rmw(AO_RTI_PWR_SYS_CPU_CNTL0, BIT(cpu), 0);
	k_busy_wait(5);
	aml_rmw(HHI_SYS_CPU_RESET_CNTL, BIT(cpu), 0);
	aml_rmw(SYS_CPU_CFG7, 0, CFG7_CORE_ON(cpu));
	aml_rmw(AO_SEC_GP_CFG7, 0, GP_CFG7_WARM(cpu));

	return 0;
}

/* Cores 1-3; CPU0 goes down with the cluster */
static void core_off(unsigned int cpu)
{
	if (cpu == 0U) {
		return;
	}

	aml_rmw(SYS_CPU_CFG7, CFG7_CORE_ON(cpu), 0);
	aml_rmw(AO_RTI_PWR_SYS_CPU_CNTL0, 0, BIT(cpu));
	aml_rmw(HHI_SYS_CPU_RESET_CNTL, 0, BIT(cpu));
	aml_rmw(AO_RTI_PWR_SYS_CPU_CNTL1, 0, CNTL1_SWITCH(cpu));
	aml_rmw(AO_RTI_PWR_SYS_CPU_MEM_PD0, 0, PD0_CORE(cpu));
	aml_rmw(AO_SEC_GP_CFG7, GP_CFG7_WARM(cpu), 0);
}

int aml_cpu_off(unsigned int cluster, unsigned int cpu)
{
	if (!valid(cluster, cpu)) {
		return -EINVAL;
	}
	k_busy_wait(OFF_DELAY_US);
	core_off(cpu);

	return 0;
}

int aml_cpu_restart(unsigned int cluster, unsigned int cpu)
{
	if (!valid(cluster, cpu)) {
		return -EINVAL;
	}
	core_off(cpu);

	return aml_cpu_on(cluster, cpu);
}

/*
 * At PSCI SYSTEM_OFF the cores are parked in WFI without preparing for power-down: their state
 * is lost anyway. As Amlogic's BL30 powers off (0x10004e76), the cluster goes too, with CPU0.
 */
void aml_cpus_off(void)
{
	for (unsigned int cpu = 1U; cpu < aml_cluster_cpus(0); cpu++) {
		if (core_on(cpu)) {
			core_off(cpu);
		}
	}
	aml_cluster_off(0);
}

/* Amlogic's BL30 also clears HHI_SYS_CPU_CLK_CNTL here: not reproduced, as on SM1 and G12B. */
int aml_cluster_off(unsigned int cluster)
{
	if (cluster != 0U) {
		return -EINVAL;
	}

	aml_rmw(AO_RTI_PWR_SYS_CPU_CNTL1, CNTL1_CLUSTER, 0);
	aml_rmw(CLUSTER_RESET_N, CLUSTER_RESET_N_ALL, 0);
	aml_rmw(AO_RTI_PWR_SYS_CPU_CNTL0, 0, CNTL0_CLUSTER_ISO);
	k_busy_wait(10);
	aml_rmw(AO_RTI_PWR_SYS_CPU_MEM_PD0, 0, PD0_CLUSTER);
	aml_rmw(AO_RTI_PWR_SYS_CPU_MEM_PD1, 0, PD1_CLUSTER);

	return 0;
}

int aml_cluster_on(unsigned int cluster)
{
	if (cluster != 0U) {
		return -EINVAL;
	}

	aml_rmw(AO_RTI_PWR_SYS_CPU_MEM_PD0, PD0_CLUSTER, 0);
	aml_rmw(AO_RTI_PWR_SYS_CPU_MEM_PD1, PD1_CLUSTER, 0);
	k_busy_wait(10);
	aml_rmw(AO_RTI_PWR_SYS_CPU_CNTL1, CNTL1_CLUSTER, 0);
	aml_rmw(CLUSTER_RESET_N, CLUSTER_RESET_N_ALL, 0);
	k_busy_wait(5);
	aml_rmw(AO_RTI_PWR_SYS_CPU_CNTL0, CNTL0_CLUSTER_ISO, 0);
	aml_rmw(AO_RTI_PWR_SYS_CPU_CNTL1, 0, CNTL1_CLUSTER);
	aml_rmw(CLUSTER_RESET_N, 0, CLUSTER_RESET_N_ALL);

	return 0;
}
