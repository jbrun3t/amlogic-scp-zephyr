/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * G12B: cluster 0 has two Cortex-A53, cluster 1 four Cortex-A73, without P-channel. Both clusters
 * have the same controls in their own registers: a power switch per core with its acknowledge
 * (AO_RTI_PWR_SYS_CPU(B)_CNTL1), an isolation per core and for the cluster (CNTL0), memory
 * power-down bits (MEM_PD0/1), a reset per core (HHI_SYS_CPU(B)_RESET_CNTL) and one for the
 * cluster logic, and status bits: core n in WFI (SYS_CPU(B)_STATUS0 bit 17 + n, the L2 at bit 25)
 * and core n running (STATUS4 bit n: set by a core up and running its software, clear while it is
 * powered down, and while it is powered but not yet that far: whether a core has power is read
 * from its switch instead). The sequences are those of Amlogic's G12B BL30, with the longer of
 * its two clusters' delays, except the power-on of a core: it waits for the acknowledge of its
 * switch, 5 us after the memories and the isolation, and sets the warm boot flag (AO_SEC_GP_CFG7)
 * as the core leaves reset. The cluster 0 cores start through the BootROM, which reads the flag
 * then; the cluster 1 cores start at their reset vector, and nothing is known to read theirs.
 */
#define DT_DRV_COMPAT amlogic_g12b_ap_power

#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#include "aml_io.h"
#include "aml_ap_power_amlogic.h"

#define CLUSTERS		2

/* AO_RTI_PWR_SYS_CPU(B)_* (pwr0, pwr1); the MEM_PD offsets differ (struct cluster) */
#define CNTL0			0x00
#define CNTL1			0x04
/* SYS_CPU(B)_* (cpu0, cpu1, from SYS_CPU(B)_CFG0) */
#define CFG7			0x1c
#define CFG10			0x28
#define STATUS0			0x38

#define CNTL1_SWITCH(n)		(3U << (2U * ((n) + 1U)))
#define CNTL1_ACK(n)		BIT(16U + (n))	/* power acknowledge, 1: powered down */
#define CNTL0_CLUSTER_ISO	BIT(4)
#define CFG7_CORE_ON(n)		BIT(16U + (n))	/* set by Amlogic's BL30 once powered */
#define CFG7_TIMER		BIT(25)		/* set: the cluster's counters run offset */
#define CFG10_WAKE		0x3cf0
#define STATUS0_WFI(n)		BIT(17U + (n))
#define STATUS0_L2_WFI		BIT(25)
/* Memory power-down: core 0 in PD1[3:0], core n > 0 in PD0[35-4n:32-4n]; the L2 in PD0, PD1 */
#define PD0_CORE(n)		((n) == 0U ? 0U : GENMASK(35U - 4U * (n), 32U - 4U * (n)))
#define PD1_CORE(n)		((n) == 0U ? GENMASK(3, 0) : 0U)
#define PD0_L2_RAMS		18U
#define PD0_L2			GENMASK(PD0_L2_RAMS - 1U, 0)
#define PD1_L2			BIT(4)

#define SWITCH_TIMEOUT_US	1000
#define WFI_TIMEOUT_US		100000

/* What differs between the clusters beyond their register blocks */
static const struct cluster {
	uint8_t mem_pd0, mem_pd1;
	uint32_t gp_cfg7_shift, reset_n_mask;
} clusters[CLUSTERS] = {
	{
		.mem_pd0 = 0x14, .mem_pd1 = 0x18,
		.gp_cfg7_shift = 8, .reset_n_mask = GENMASK(15, 0),
	},
	{
		.mem_pd0 = 0x08, .mem_pd1 = 0x0c,
		.gp_cfg7_shift = 12, .reset_n_mask = GENMASK(31, 16),
	},
};

struct aml_ap_power_g12b_config {
	struct aml_ap_power_topology topology;
	/* by cluster: AO power, HHI_SYS_CPU(B)_RESET_CNTL, CPU configuration and status */
	mm_reg_t pwr[CLUSTERS];
	mm_reg_t reset[CLUSTERS];
	mm_reg_t cpu[CLUSTERS];
	/* AO_SEC_GP_CFG7 */
	mm_reg_t warm;
	/* [15:0] cluster 0, [31:16] cluster 1 */
	mm_reg_t cluster_reset;
};

static bool valid(const struct device *dev, unsigned int cluster, unsigned int cpu)
{
	return cluster < CLUSTERS && cpu < aml_ap_power_cluster_cpus(dev, cluster);
}

static bool cluster_powered(const struct device *dev, unsigned int cl)
{
	const struct aml_ap_power_g12b_config *cfg = dev->config;
	const struct cluster *c = &clusters[cl];

	return (sys_read32(cfg->cluster_reset) & c->reset_n_mask) == c->reset_n_mask &&
	       (sys_read32(cfg->pwr[cl] + CNTL0) & CNTL0_CLUSTER_ISO) == 0U;
}

/* The power switch as cpu_on and core_force_off set it */
static bool core_switched_on(const struct device *dev, unsigned int cl, unsigned int cpu)
{
	const struct aml_ap_power_g12b_config *cfg = dev->config;

	return (sys_read32(cfg->pwr[cl] + CNTL1) & CNTL1_SWITCH(cpu)) == 0U;
}

static bool core_wfi(const struct device *dev, unsigned int cl, unsigned int cpu)
{
	const struct aml_ap_power_g12b_config *cfg = dev->config;

	return (sys_read32(cfg->cpu[cl] + STATUS0) & STATUS0_WFI(cpu)) != 0U;
}

static bool aml_ap_power_g12b_cpu_powered(const struct device *dev, unsigned int cluster,
					  unsigned int cpu)
{
	return valid(dev, cluster, cpu) && core_switched_on(dev, cluster, cpu);
}

static int aml_ap_power_g12b_cluster_on(const struct device *dev, unsigned int cluster);

static int aml_ap_power_g12b_cpu_on(const struct device *dev, unsigned int cluster,
				    unsigned int cpu)
{
	const struct aml_ap_power_g12b_config *cfg = dev->config;
	const struct cluster *c;
	mm_reg_t pwr;
	int ret;

	if (!valid(dev, cluster, cpu)) {
		return -EINVAL;
	}
	c = &clusters[cluster];
	pwr = cfg->pwr[cluster];
	/* a cluster nothing has used yet is off: Amlogic's BL30 powers it with its first core */
	if (!cluster_powered(dev, cluster)) {
		ret = aml_ap_power_g12b_cluster_on(dev, cluster);
		if (ret != 0) {
			return ret;
		}
	}

	aml_rmw(cfg->reset[cluster], 0, BIT(cpu));
	aml_rmw(pwr + CNTL1, CNTL1_SWITCH(cpu), 0);
	if (!WAIT_FOR((sys_read32(pwr + CNTL1) & CNTL1_ACK(cpu)) == 0U, SWITCH_TIMEOUT_US, NULL)) {
		printk("scp: cluster%u cpu%u: no power switch acknowledge (cntl1 0x%08x)\n",
		       cluster, cpu, sys_read32(pwr + CNTL1));
		return -ETIMEDOUT;
	}
	aml_rmw(pwr + c->mem_pd0, PD0_CORE(cpu), 0);
	aml_rmw(pwr + c->mem_pd1, PD1_CORE(cpu), 0);
	k_busy_wait(5);
	aml_rmw(pwr + CNTL0, BIT(cpu), 0);
	k_busy_wait(5);
	aml_rmw(cfg->reset[cluster], BIT(cpu), 0);
	aml_rmw(cfg->cpu[cluster] + CFG7, 0, CFG7_CORE_ON(cpu));
	aml_rmw(cfg->warm, 0, BIT(c->gp_cfg7_shift + cpu));
	/* no core status awaited: its software may not run until the SCP serves other requests */

	return 0;
}

static void core_force_off(const struct device *dev, unsigned int cluster, unsigned int cpu)
{
	const struct aml_ap_power_g12b_config *cfg = dev->config;
	const struct cluster *c = &clusters[cluster];
	mm_reg_t pwr = cfg->pwr[cluster];

	aml_rmw(cfg->cpu[cluster] + CFG7, CFG7_CORE_ON(cpu), 0);
	aml_rmw(cfg->reset[cluster], 0, BIT(cpu));
	k_busy_wait(10);
	aml_rmw(pwr + CNTL0, 0, BIT(cpu));
	k_busy_wait(5);
	aml_rmw(pwr + c->mem_pd0, 0, PD0_CORE(cpu));
	aml_rmw(pwr + c->mem_pd1, 0, PD1_CORE(cpu));
	k_busy_wait(50);
	aml_rmw(pwr + CNTL1, 0, CNTL1_SWITCH(cpu));
	/*
	 * The caller arms the wake line of the core next. Armed within microseconds of the cut,
	 * a Cortex-A73 core ends up powered, out of reset and not executing after some tens of
	 * power cycles (VIM3). The cause is not known: the acknowledge of the switch is no
	 * substitute, nor is holding the next power-on until the core has been off this long.
	 */
	k_busy_wait(100);
	aml_rmw(cfg->warm, BIT(c->gp_cfg7_shift + cpu), 0);
}

static int aml_ap_power_g12b_cpu_off(const struct device *dev, unsigned int cluster,
				     unsigned int cpu)
{
	const struct aml_ap_power_g12b_config *cfg = dev->config;

	if (!valid(dev, cluster, cpu)) {
		return -EINVAL;
	}
	if (!WAIT_FOR(core_wfi(dev, cluster, cpu), WFI_TIMEOUT_US, k_busy_wait(5))) {
		printk("scp: cluster%u cpu%u not idle (status0 0x%08x)\n", cluster, cpu,
		       sys_read32(cfg->cpu[cluster] + STATUS0));
		return -ETIMEDOUT;
	}
	core_force_off(dev, cluster, cpu);

	return 0;
}

static int aml_ap_power_g12b_cpu_restart(const struct device *dev, unsigned int cluster,
					 unsigned int cpu)
{
	if (!valid(dev, cluster, cpu)) {
		return -EINVAL;
	}
	core_force_off(dev, cluster, cpu);

	return aml_ap_power_g12b_cpu_on(dev, cluster, cpu);
}

/*
 * At PSCI SYSTEM_OFF the cores are parked in WFI without preparing for power-down: their state
 * is lost anyway.
 */
static void aml_ap_power_g12b_cpus_off(const struct device *dev)
{
	for (unsigned int cl = 0; cl < CLUSTERS; cl++) {
		for (unsigned int cpu = 0; cpu < aml_ap_power_cluster_cpus(dev, cl); cpu++) {
			if (core_switched_on(dev, cl, cpu)) {
				core_force_off(dev, cl, cpu);
			}
		}
	}
}

static int aml_ap_power_g12b_cluster_off(const struct device *dev, unsigned int cluster)
{
	const struct aml_ap_power_g12b_config *cfg = dev->config;
	const struct cluster *c;

	if (!valid(dev, cluster, 0)) {
		return -EINVAL;
	}
	c = &clusters[cluster];
	for (unsigned int cpu = 0; cpu < aml_ap_power_cluster_cpus(dev, cluster); cpu++) {
		if (core_switched_on(dev, cluster, cpu)) {
			printk("scp: cluster%u off: cpu%u is on\n", cluster, cpu);
			return -EBUSY;
		}
	}
	if (!WAIT_FOR((sys_read32(cfg->cpu[cluster] + STATUS0) & STATUS0_L2_WFI) != 0U,
		      WFI_TIMEOUT_US, k_busy_wait(5))) {
		printk("scp: cluster%u off: l2 not idle (status0 0x%08x)\n", cluster,
		       sys_read32(cfg->cpu[cluster] + STATUS0));
		return -ETIMEDOUT;
	}

	aml_rmw(cfg->cluster_reset, c->reset_n_mask, 0);
	k_busy_wait(5);
	aml_rmw(cfg->pwr[cluster] + CNTL0, 0, CNTL0_CLUSTER_ISO);
	k_busy_wait(5);
	aml_rmw(cfg->pwr[cluster] + c->mem_pd0, 0, PD0_L2);
	aml_rmw(cfg->pwr[cluster] + c->mem_pd1, 0, PD1_L2);
	k_busy_wait(100);

	return 0;
}

static int aml_ap_power_g12b_cluster_on(const struct device *dev, unsigned int cluster)
{
	const struct aml_ap_power_g12b_config *cfg = dev->config;
	const struct cluster *c;

	if (!valid(dev, cluster, 0)) {
		return -EINVAL;
	}
	c = &clusters[cluster];

	/* the L2 RAMs come up one at a time, as Amlogic's BL30 does it */
	for (unsigned int bit = 0; bit < PD0_L2_RAMS; bit++) {
		aml_rmw(cfg->pwr[cluster] + c->mem_pd0, BIT(bit), 0);
		k_busy_wait(5);
	}
	aml_rmw(cfg->pwr[cluster] + c->mem_pd1, PD1_L2, 0);
	k_busy_wait(50);
	aml_rmw(cfg->cluster_reset, c->reset_n_mask, 0);
	k_busy_wait(30);
	aml_rmw(cfg->pwr[cluster] + CNTL0, CNTL0_CLUSTER_ISO, 0);
	k_busy_wait(30);
	aml_rmw(cfg->cluster_reset, 0, c->reset_n_mask);
	k_busy_wait(100);
	/* cleared at each power-on: nothing shows it survives the cluster being off */
	aml_rmw(cfg->cpu[cluster] + CFG7, CFG7_TIMER, 0);

	return 0;
}

static int aml_ap_power_g12b_init(const struct device *dev)
{
	const struct aml_ap_power_g12b_config *cfg = dev->config;

	for (unsigned int cl = 0; cl < CLUSTERS; cl++) {
		/* lets the cores' wake requests reach the M3's NVIC; bit meanings unknown */
		aml_rmw(cfg->cpu[cl] + CFG10, 0, CFG10_WAKE);
		/* a cluster already on at start gets no cluster_on */
		aml_rmw(cfg->cpu[cl] + CFG7, CFG7_TIMER, 0);
	}

	return aml_ap_power_amlogic_wake_init(dev);
}

static DEVICE_API(aml_ap_power,aml_ap_power_g12b_api) = {
	.cpu_on = aml_ap_power_g12b_cpu_on,
	.cpu_off = aml_ap_power_g12b_cpu_off,
	.cpu_restart = aml_ap_power_g12b_cpu_restart,
	.cpu_powered = aml_ap_power_g12b_cpu_powered,
	.cpus_off = aml_ap_power_g12b_cpus_off,
	.cluster_off = aml_ap_power_g12b_cluster_off,
	.cluster_on = aml_ap_power_g12b_cluster_on,
	.cpu_wake_arm = aml_ap_power_amlogic_cpu_wake_arm,
	.cpu_wake_disarm = aml_ap_power_amlogic_cpu_wake_disarm,
	.cpus_wake_disarm = aml_ap_power_amlogic_cpus_wake_disarm,
};

#define AML_AP_POWER_G12B_DEFINE(inst)                                                             \
	BUILD_ASSERT(DT_INST_PROP_LEN(inst, amlogic_cluster_cpus) == CLUSTERS, "two clusters");    \
	AML_AP_POWER_AMLOGIC_WAKE_DEFINE(inst)                                                     \
	static const struct aml_ap_power_g12b_config aml_ap_power_g12b_config_##inst = {           \
		.topology = AML_AP_POWER_AMLOGIC_TOPOLOGY(inst),                                   \
		.pwr = { DT_INST_REG_ADDR_BY_NAME(inst, pwr0),                                     \
			 DT_INST_REG_ADDR_BY_NAME(inst, pwr1) },                                   \
		.reset = { DT_INST_REG_ADDR_BY_NAME(inst, reset0),                                 \
			   DT_INST_REG_ADDR_BY_NAME(inst, reset1) },                               \
		.cpu = { DT_INST_REG_ADDR_BY_NAME(inst, cpu0),                                     \
			 DT_INST_REG_ADDR_BY_NAME(inst, cpu1) },                                   \
		.warm = DT_INST_REG_ADDR_BY_NAME(inst, warm),                                      \
		.cluster_reset = DT_INST_REG_ADDR_BY_NAME(inst, cluster_reset),                    \
	};                                                                                         \
	DEVICE_DT_INST_DEFINE(inst, aml_ap_power_g12b_init, NULL,                                  \
			      AML_AP_POWER_AMLOGIC_WAKE_DATA(inst),                                \
			      &aml_ap_power_g12b_config_##inst, PRE_KERNEL_1,                      \
			      CONFIG_AML_AP_POWER_INIT_PRIORITY, &aml_ap_power_g12b_api);

DT_INST_FOREACH_STATUS_OKAY(AML_AP_POWER_G12B_DEFINE)
