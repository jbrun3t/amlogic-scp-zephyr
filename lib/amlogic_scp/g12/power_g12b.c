/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * G12B: cluster 0 has two Cortex-A53, cluster 1 four Cortex-A73, without P-channel. Both clusters
 * have the same controls in their own registers: a power switch per core with its acknowledge
 * (AO_RTI_PWR_SYS_CPU(B)_CNTL1), an isolation per core and for the cluster (CNTL0), memory
 * power-down bits (MEM_PD0/1), a reset per core (HHI_SYS_CPU(B)_RESET_CNTL) and one for the
 * cluster logic, and status bits: core n in WFI (SYS_CPU(B)_STATUS0 bit 17 + n, the L2 at bit 25)
 * and core n powered (STATUS4 bit n). The sequences are those of Amlogic's G12B BL30, with the
 * longer of its two clusters' delays, except before the warm boot flag (AO_SEC_GP_CFG7): the
 * cluster 0 cores start through the BootROM, which reads it as soon as the core leaves reset.
 */
#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#include "aml_io.h"
#include "aml_power.h"

#define AO_SEC_GP_CFG7		0xff80025c
#define CLUSTER_RESET_N		0xff64e044	/* [15:0] cluster 0, [31:16] cluster 1 */

#define CNTL1_SWITCH(n)		(3U << (2U * ((n) + 1U)))
#define CNTL1_ACK(n)		BIT(16U + (n))
#define CNTL0_CLUSTER_ISO	BIT(4)
#define CFG7_CORE_ON(n)		BIT(16U + (n))	/* set by Amlogic's BL30 once powered */
#define STATUS0_WFI(n)		BIT(17U + (n))
#define STATUS0_L2_WFI		BIT(25)
/* Memory power-down: core 0 in PD1[3:0], core n > 0 in PD0[35-4n:32-4n]; the L2 in PD0, PD1 */
#define PD0_CORE(n)		((n) == 0U ? 0U : GENMASK(35U - 4U * (n), 32U - 4U * (n)))
#define PD1_CORE(n)		((n) == 0U ? GENMASK(3, 0) : 0U)
#define PD0_L2_RAMS		18U
#define PD0_L2			GENMASK(PD0_L2_RAMS - 1U, 0)
#define PD1_L2			BIT(4)

#define SWITCH_TIMEOUT_US	1000
#define STATE_TIMEOUT_US	1000
#define WFI_TIMEOUT_US		100000

static const struct cluster {
	uint32_t cntl0, cntl1, mem_pd0, mem_pd1;
	uint32_t reset, cfg7, status0, status4;
	uint32_t gp_cfg7_shift, reset_n_mask;
	uint32_t warm_flag_delay_us;
} clusters[] = {
	{
		.cntl0 = 0xff8000e0, .cntl1 = 0xff8000e4,
		.mem_pd0 = 0xff8000f4, .mem_pd1 = 0xff8000f8,
		.reset = 0xff63c160, .cfg7 = 0xff634664,
		.status0 = 0xff634680, .status4 = 0xff634690,
		.gp_cfg7_shift = 8, .reset_n_mask = GENMASK(15, 0),
		.warm_flag_delay_us = 0,
	},
	{
		.cntl0 = 0xff800348, .cntl1 = 0xff80034c,
		.mem_pd0 = 0xff800350, .mem_pd1 = 0xff800354,
		.reset = 0xff63c204, .cfg7 = 0xff6347a4,
		.status0 = 0xff6347c0, .status4 = 0xff6347d0,
		.gp_cfg7_shift = 12, .reset_n_mask = GENMASK(31, 16),
		.warm_flag_delay_us = 200,
	},
};

static const struct cluster *get_cluster(unsigned int cluster, unsigned int cpu)
{
	if (cluster >= ARRAY_SIZE(clusters) || cpu >= aml_cluster_cpus(cluster)) {
		return NULL;
	}

	return &clusters[cluster];
}

static bool cluster_powered(const struct cluster *c)
{
	return (sys_read32(CLUSTER_RESET_N) & c->reset_n_mask) == c->reset_n_mask &&
	       (sys_read32(c->cntl0) & CNTL0_CLUSTER_ISO) == 0U;
}

static bool core_powered(const struct cluster *c, unsigned int cpu)
{
	return (sys_read32(c->status4) & BIT(cpu)) != 0U;
}

static bool core_wfi(const struct cluster *c, unsigned int cpu)
{
	return (sys_read32(c->status0) & STATUS0_WFI(cpu)) != 0U;
}

bool aml_cpu_powered(unsigned int cluster, unsigned int cpu)
{
	const struct cluster *c = get_cluster(cluster, cpu);

	return c != NULL && core_powered(c, cpu);
}

int aml_cpu_on(unsigned int cluster, unsigned int cpu)
{
	const struct cluster *c = get_cluster(cluster, cpu);
	uint32_t ack;
	int ret;

	if (c == NULL) {
		return -EINVAL;
	}
	/* a cluster nothing has used yet is off: Amlogic's BL30 powers it with its first core */
	if (!cluster_powered(c)) {
		ret = aml_cluster_on(cluster);
		if (ret != 0) {
			return ret;
		}
	}

	ack = sys_read32(c->cntl1) & CNTL1_ACK(cpu);
	aml_rmw(c->reset, 0, BIT(cpu));
	aml_rmw(c->cntl1, CNTL1_SWITCH(cpu), 0);
	if (!WAIT_FOR((sys_read32(c->cntl1) & CNTL1_ACK(cpu)) != ack, SWITCH_TIMEOUT_US,
		      k_busy_wait(1))) {
		printk("scp: cluster%u cpu%u: no power switch acknowledge (cntl1 0x%08x)\n",
		       cluster, cpu, sys_read32(c->cntl1));
		return -ETIMEDOUT;
	}
	k_busy_wait(50);
	aml_rmw(c->mem_pd0, PD0_CORE(cpu), 0);
	aml_rmw(c->mem_pd1, PD1_CORE(cpu), 0);
	k_busy_wait(100);
	aml_rmw(c->cntl0, BIT(cpu), 0);
	k_busy_wait(10);
	aml_rmw(c->reset, BIT(cpu), 0);
	aml_rmw(c->cfg7, 0, CFG7_CORE_ON(cpu));
	k_busy_wait(c->warm_flag_delay_us);
	aml_rmw(AO_SEC_GP_CFG7, 0, BIT(c->gp_cfg7_shift + cpu));

	if (!WAIT_FOR(core_powered(c, cpu), STATE_TIMEOUT_US, k_busy_wait(1))) {
		printk("scp: cluster%u cpu%u power on failed (status4 0x%08x)\n", cluster, cpu,
		       sys_read32(c->status4));
		return -ETIMEDOUT;
	}

	return 0;
}

static void core_force_off(const struct cluster *c, unsigned int cpu)
{
	aml_rmw(c->cfg7, CFG7_CORE_ON(cpu), 0);
	aml_rmw(c->reset, 0, BIT(cpu));
	k_busy_wait(10);
	aml_rmw(c->cntl0, 0, BIT(cpu));
	k_busy_wait(5);
	aml_rmw(c->mem_pd0, 0, PD0_CORE(cpu));
	aml_rmw(c->mem_pd1, 0, PD1_CORE(cpu));
	k_busy_wait(50);
	aml_rmw(c->cntl1, 0, CNTL1_SWITCH(cpu));
	k_busy_wait(100);
	aml_rmw(AO_SEC_GP_CFG7, BIT(c->gp_cfg7_shift + cpu), 0);
}

int aml_cpu_off(unsigned int cluster, unsigned int cpu)
{
	const struct cluster *c = get_cluster(cluster, cpu);

	if (c == NULL) {
		return -EINVAL;
	}
	if (!WAIT_FOR(core_wfi(c, cpu), WFI_TIMEOUT_US, k_busy_wait(5))) {
		printk("scp: cluster%u cpu%u not idle (status0 0x%08x)\n", cluster, cpu,
		       sys_read32(c->status0));
		return -ETIMEDOUT;
	}
	core_force_off(c, cpu);

	return 0;
}

int aml_cpu_restart(unsigned int cluster, unsigned int cpu)
{
	const struct cluster *c = get_cluster(cluster, cpu);

	if (c == NULL) {
		return -EINVAL;
	}
	core_force_off(c, cpu);

	return aml_cpu_on(cluster, cpu);
}

/*
 * At PSCI SYSTEM_OFF the cores are parked in WFI without preparing for power-down: their state
 * is lost anyway.
 */
void aml_cpus_off(void)
{
	for (unsigned int cl = 0; cl < ARRAY_SIZE(clusters); cl++) {
		for (unsigned int cpu = 0; cpu < aml_cluster_cpus(cl); cpu++) {
			if (core_powered(&clusters[cl], cpu)) {
				core_force_off(&clusters[cl], cpu);
			}
		}
	}
}

int aml_cluster_off(unsigned int cluster)
{
	const struct cluster *c = get_cluster(cluster, 0);

	if (c == NULL) {
		return -EINVAL;
	}
	if ((sys_read32(c->status4) & GENMASK(aml_cluster_cpus(cluster) - 1U, 0)) != 0U) {
		printk("scp: cluster%u off: a cpu is on (status4 0x%08x)\n", cluster,
		       sys_read32(c->status4));
		return -EBUSY;
	}
	if (!WAIT_FOR((sys_read32(c->status0) & STATUS0_L2_WFI) != 0U, WFI_TIMEOUT_US,
		      k_busy_wait(5))) {
		printk("scp: cluster%u off: l2 not idle (status0 0x%08x)\n", cluster,
		       sys_read32(c->status0));
		return -ETIMEDOUT;
	}

	aml_rmw(CLUSTER_RESET_N, c->reset_n_mask, 0);
	k_busy_wait(5);
	aml_rmw(c->cntl0, 0, CNTL0_CLUSTER_ISO);
	k_busy_wait(5);
	aml_rmw(c->mem_pd0, 0, PD0_L2);
	aml_rmw(c->mem_pd1, 0, PD1_L2);
	k_busy_wait(100);

	return 0;
}

int aml_cluster_on(unsigned int cluster)
{
	const struct cluster *c = get_cluster(cluster, 0);

	if (c == NULL) {
		return -EINVAL;
	}

	/* the L2 RAMs come up one at a time, as Amlogic's BL30 does it */
	for (unsigned int bit = 0; bit < PD0_L2_RAMS; bit++) {
		aml_rmw(c->mem_pd0, BIT(bit), 0);
		k_busy_wait(5);
	}
	aml_rmw(c->mem_pd1, PD1_L2, 0);
	k_busy_wait(50);
	aml_rmw(CLUSTER_RESET_N, c->reset_n_mask, 0);
	k_busy_wait(30);
	aml_rmw(c->cntl0, CNTL0_CLUSTER_ISO, 0);
	k_busy_wait(30);
	aml_rmw(CLUSTER_RESET_N, 0, c->reset_n_mask);
	k_busy_wait(100);

	return 0;
}
