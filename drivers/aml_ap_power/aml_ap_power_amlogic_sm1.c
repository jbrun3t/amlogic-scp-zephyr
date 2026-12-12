/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * SM1: one cluster of four Cortex-A55 with a DSU. Each core has a power switch
 * (AO_RTI_PWR_SYS_CPU_CNTL1), an isolation (CNTL0), 14 memory power-down bits (MEM_PD0/1), a reset
 * (HHI_SYS_CPU_RESET_CNTL) and a P-channel: the SCP requests a power state (PSTATE in
 * SYS_CPU_CFG1, PREQ in SYS_CPU_CFG7) and the core accepts or denies it (SYS_CPU_STATUS3+n). On
 * wake the BootROM branches to the BL31 entry in the per-CPU mailbox.
 */
#define DT_DRV_COMPAT amlogic_sm1_ap_power

#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#include "aml_io.h"
#include "aml_ap_power_amlogic.h"

/* Cortex-A55 cores of the SM1, in its one cluster */
#define SM1_CPUS			4

/* AO_RTI_PWR_SYS_CPU_* (pwr); AO_RTI_PWR_SYS_CPU_MEM_PD2 is mem_pd2 */
#define CNTL0				0x00
#define CNTL1				0x04
#define MEM_PD0				0x14
#define MEM_PD1				0x18
/* SYS_CPU_* (cpu, from SYS_CPU_CFG0) */
#define CFG1				0x04
#define CFG7				0x1c
#define CFG10				0x28
#define STATUS2				0x40
#define STATUS3(n)			(0x44 + 4 * (n))

#define CFG7_PREQ(n)			BIT(12 + (n))
#define CFG7_CORE_ON(n)			BIT(16 + (n))	/* set by Amlogic's BL30 once powered */
#define CFG7_TIMER			BIT(25)		/* set: the cluster's counters run offset */
#define CFG10_WAKE			0x3cf0
#define GP_CFG7_CORE_ON(n)		BIT(8 + (n))
#define CNTL1_SWITCH(n)			(3u << (2 * ((n) + 1)))
#define CNTL1_ACK(n)			BIT(16 + (n))	/* power acknowledge, 1: powered down */
#define STATUS_ACCEPT			GENMASK(19, 18)
#define STATUS_DENY			BIT(19)
#define STATUS_STATE			GENMASK(17, 0)

/* P-channel power states, CFG1 [8n+5:8n] for core n (A55 TRM encoding) */
#define CFG1_PSTATE(n)			(0x3fU << (8U * (n)))
#define PSTATE_OFF			0x00
#define PSTATE_ON			0x08

/* DSU: Amlogic's BL30 sequence, bit meanings unknown unless named after the A55/DSU TRMs */
#define CFG7_DSU_BIT1			BIT(1)		/* pulsed until STATUS2 bit 23 clears */
#define CFG7_DSU_PREQ			BIT(2)
#define CFG7_DSU_PSTATE			GENMASK(10, 4)
#define STATUS2_DSU_ACCEPT		GENMASK(21, 20)
#define STATUS2_DSU_DENY		BIT(21)
#define STATUS2_DSU_BIT23		BIT(23)		/* must be clear before the DSU P-channel */
#define CNTL0_DSU_ISO			BIT(4)
#define CNTL1_DSU_ON			BIT(1)
#define DSU_RESET_N_ALL			GENMASK(20, 0)
#define MEM_PD1_DSU			GENMASK(31, 24)
#define MEM_PD2_DSU			GENMASK(3, 0)
#define DSU_PSTATE_OFF			0x00
#define DSU_PSTATE_ON			0x48	/* ON with the L3 fully powered */

/*
 * P-channel and WFI polls bounded as Amlogic's BL30 bounds them (5000 reads), in time for a slower
 * or faster core; the power acknowledge poll by 20 times the 50 us BL30 waits after a switch.
 */
#define PCHAN_TIMEOUT_US		1000
#define ACK_TIMEOUT_US			1000
#define WFI_TIMEOUT_US			100000

struct aml_ap_power_sm1_config {
	struct aml_ap_power_topology topology;
	mm_reg_t pwr;
	mm_reg_t mem_pd2;
	/* HHI_SYS_CPU_RESET_CNTL */
	mm_reg_t reset;
	mm_reg_t cpu;
	/* AO_SEC_GP_CFG7 */
	mm_reg_t warm;
	/* Amlogic name unknown */
	mm_reg_t dsu_reset;
};

/* Memory power-down bits of each core in AO_RTI_PWR_SYS_CPU_MEM_PD0/1, as Amlogic's BL30 sets
 * them
 */
static const struct {
	uint32_t pd0, pd1;
} mem_pd[SM1_CPUS] = {
	{ GENMASK(13, 0), 0 },
	{ GENMASK(27, 14), 0 },
	{ GENMASK(31, 28), GENMASK(9, 0) },
	{ 0, GENMASK(23, 10) },
};

static bool valid(const struct device *dev, unsigned int cluster, unsigned int cpu)
{
	return cluster == 0U && cpu < aml_ap_power_cluster_cpus(dev, 0);
}

static bool pchan_accepted(mm_reg_t addr, uint32_t mask, uint32_t *status)
{
	*status = sys_read32(addr);
	return (*status & mask) != 0U;
}

/* Wait for the answer to a P-channel request: 0 accepted, -EBUSY denied or -ETIMEDOUT */
static int pchan_wait(mm_reg_t addr, uint32_t accept, uint32_t deny, uint32_t *status)
{
	if (!WAIT_FOR(pchan_accepted(addr, accept, status), PCHAN_TIMEOUT_US, NULL)) {
		return -ETIMEDOUT;
	}

	return (*status & accept) == deny ? -EBUSY : 0;
}

/* Request a P-channel power state; on denial or time-out the previous state is requested back. */
static int pchan_request(const struct device *dev, unsigned int cpu, uint32_t pstate)
{
	const struct aml_ap_power_sm1_config *cfg = dev->config;
	unsigned int shift = cpu * 8;
	uint32_t old = (sys_read32(cfg->cpu + CFG1) & CFG1_PSTATE(cpu)) >> shift;
	uint32_t st = 0;
	int ret;

	aml_rmw(cfg->cpu + CFG7, CFG7_PREQ(cpu), 0);
	aml_rmw(cfg->cpu + CFG1, CFG1_PSTATE(cpu), pstate << shift);
	aml_rmw(cfg->cpu + CFG7, 0, CFG7_PREQ(cpu));

	ret = pchan_wait(cfg->cpu + STATUS3(cpu), STATUS_ACCEPT, STATUS_DENY, &st);

	aml_rmw(cfg->cpu + CFG7, CFG7_PREQ(cpu), 0);
	if (ret) {
		printk("scp: cpu%u pstate 0x%x %s (status 0x%08x)\n", cpu, pstate,
		       ret == -EBUSY ? "denied" : "timed out", st);
		aml_rmw(cfg->cpu + CFG1, CFG1_PSTATE(cpu), old << shift);
	}

	return ret;
}

/* The power switch as cpu_on and cpu_force_off set it */
static bool core_switched_on(const struct device *dev, unsigned int cpu)
{
	const struct aml_ap_power_sm1_config *cfg = dev->config;

	return (sys_read32(cfg->pwr + CNTL1) & CNTL1_SWITCH(cpu)) == 0U;
}

/* Wait for the power acknowledge of a core to follow its switch: false, reported, on time-out */
static bool switch_ack_wait(const struct device *dev, unsigned int cpu, bool on)
{
	const struct aml_ap_power_sm1_config *cfg = dev->config;
	uint32_t ack = on ? 0U : CNTL1_ACK(cpu);

	if (!WAIT_FOR((sys_read32(cfg->pwr + CNTL1) & CNTL1_ACK(cpu)) == ack, ACK_TIMEOUT_US,
		      NULL)) {
		printk("scp: cpu%u power %s not acknowledged (cntl1 0x%08x)\n", cpu,
		       on ? "on" : "off", sys_read32(cfg->pwr + CNTL1));
		return false;
	}

	return true;
}

static bool core_idle(const struct device *dev, unsigned int cpu)
{
	const struct aml_ap_power_sm1_config *cfg = dev->config;

	return !(sys_read32(cfg->cpu + STATUS3(cpu)) & STATUS_STATE);
}

static bool aml_ap_power_sm1_cpu_powered(const struct device *dev, unsigned int cluster,
					 unsigned int cpu)
{
	return valid(dev, cluster, cpu) && core_switched_on(dev, cpu);
}

static int aml_ap_power_sm1_cpu_on(const struct device *dev, unsigned int cluster, unsigned int cpu)
{
	const struct aml_ap_power_sm1_config *cfg = dev->config;
	unsigned int shift = cpu * 8;
	uint32_t st = 0;
	bool acked;
	int ret;

	if (!valid(dev, cluster, cpu)) {
		return -EINVAL;
	}

	aml_rmw(cfg->warm, 0, GP_CFG7_CORE_ON(cpu));
	aml_rmw(cfg->reset, 0, BIT(cpu));
	/* the P-channel request is acknowledged once the core has power, at the end */
	aml_rmw(cfg->cpu + CFG7, CFG7_PREQ(cpu), 0);
	aml_rmw(cfg->cpu + CFG1, CFG1_PSTATE(cpu), PSTATE_ON << shift);
	aml_rmw(cfg->cpu + CFG7, 0, CFG7_PREQ(cpu));
	aml_rmw(cfg->pwr + CNTL1, CNTL1_SWITCH(cpu), 0);
	acked = switch_ack_wait(dev, cpu, true);
	aml_rmw(cfg->pwr + MEM_PD0, mem_pd[cpu].pd0, 0);
	aml_rmw(cfg->pwr + MEM_PD1, mem_pd[cpu].pd1, 0);
	k_busy_wait(5);
	aml_rmw(cfg->pwr + CNTL0, BIT(cpu), 0);
	k_busy_wait(5);
	aml_rmw(cfg->reset, BIT(cpu), 0);
	aml_rmw(cfg->cpu + CFG7, 0, CFG7_CORE_ON(cpu));

	ret = pchan_wait(cfg->cpu + STATUS3(cpu), STATUS_ACCEPT, STATUS_DENY, &st);
	aml_rmw(cfg->cpu + CFG7, CFG7_PREQ(cpu), 0);
	/* no core status awaited: its software may not run until the SCP serves other requests */
	if (ret) {
		printk("scp: cpu%u power on failed: %d (status 0x%08x)\n", cpu, ret,
		       sys_read32(cfg->cpu + STATUS3(cpu)));
	}

	return acked ? ret : -ETIMEDOUT;
}

/*
 * Power a core down: reset, isolation, memories, switch. Without a P-channel agreement first, for
 * a core that never prepared for power-down (no CPU_OFF), when its state is lost anyway.
 */
static void cpu_force_off(const struct device *dev, unsigned int cpu)
{
	const struct aml_ap_power_sm1_config *cfg = dev->config;

	aml_rmw(cfg->cpu + CFG7, CFG7_CORE_ON(cpu), 0);
	aml_rmw(cfg->reset, 0, BIT(cpu));
	k_busy_wait(5);
	aml_rmw(cfg->pwr + CNTL0, 0, BIT(cpu));
	aml_rmw(cfg->pwr + MEM_PD0, 0, mem_pd[cpu].pd0);
	aml_rmw(cfg->pwr + MEM_PD1, 0, mem_pd[cpu].pd1);
	k_busy_wait(5);
	aml_rmw(cfg->pwr + CNTL1, 0, CNTL1_SWITCH(cpu));
	(void)switch_ack_wait(dev, cpu, false);
	aml_rmw(cfg->warm, GP_CFG7_CORE_ON(cpu), 0);
}

static int aml_ap_power_sm1_cpu_off(const struct device *dev, unsigned int cluster,
				    unsigned int cpu)
{
	const struct aml_ap_power_sm1_config *cfg = dev->config;
	int ret;

	if (!valid(dev, cluster, cpu)) {
		return -EINVAL;
	}

	if (!WAIT_FOR(core_idle(dev, cpu), WFI_TIMEOUT_US, k_busy_wait(5))) {
		printk("scp: cpu%u not idle (status 0x%08x)\n", cpu,
		       sys_read32(cfg->cpu + STATUS3(cpu)));
		return -ETIMEDOUT;
	}

	ret = pchan_request(dev, cpu, PSTATE_OFF);
	if (ret) {
		return ret;
	}
	k_busy_wait(5);
	cpu_force_off(dev, cpu);

	return 0;
}

/*
 * Request a DSU P-channel power state, as for a core; returns the previous one, requested back if
 * dsu_pchan_ack() sees a denial. The DSU answers on STATUS2.
 */
static uint32_t dsu_pchan_request(const struct device *dev, uint32_t pstate)
{
	const struct aml_ap_power_sm1_config *cfg = dev->config;
	uint32_t old = FIELD_GET(CFG7_DSU_PSTATE, sys_read32(cfg->cpu + CFG7));

	aml_rmw(cfg->cpu + CFG7, CFG7_DSU_PREQ, 0);
	aml_rmw(cfg->cpu + CFG7, CFG7_DSU_PSTATE, FIELD_PREP(CFG7_DSU_PSTATE, pstate));
	aml_rmw(cfg->cpu + CFG7, 0, CFG7_DSU_PREQ);
	return old;
}

static int dsu_pchan_ack(const struct device *dev, uint32_t old)
{
	const struct aml_ap_power_sm1_config *cfg = dev->config;
	uint32_t st = 0;
	int ret;

	ret = pchan_wait(cfg->cpu + STATUS2, STATUS2_DSU_ACCEPT, STATUS2_DSU_DENY, &st);
	if (ret == -EBUSY) {
		aml_rmw(cfg->cpu + CFG7, CFG7_DSU_PSTATE, FIELD_PREP(CFG7_DSU_PSTATE, old));
	}
	aml_rmw(cfg->cpu + CFG7, CFG7_DSU_PREQ, 0);
	if (ret == 0 && !WAIT_FOR(!(sys_read32(cfg->cpu + STATUS2) & STATUS2_DSU_ACCEPT),
				  PCHAN_TIMEOUT_US, k_busy_wait(1))) {
		ret = -ETIMEDOUT;
	}
	if (ret) {
		printk("scp: dsu pstate %s (status2 0x%08x)\n",
		       ret == -EBUSY ? "denied" : "timed out", st);
	}

	return ret;
}

static int aml_ap_power_sm1_cluster_off(const struct device *dev, unsigned int cluster)
{
	const struct aml_ap_power_sm1_config *cfg = dev->config;
	uint32_t old;
	int ret;

	if (cluster != 0U) {
		return -EINVAL;
	}
	for (unsigned int cpu = 0; cpu < SM1_CPUS; cpu++) {
		if (core_switched_on(dev, cpu)) {
			printk("scp: cluster off: cpu%u on (status 0x%08x)\n", cpu,
			       sys_read32(cfg->cpu + STATUS3(cpu)));
			return -EBUSY;
		}
	}

	while (sys_read32(cfg->cpu + STATUS2) & STATUS2_DSU_BIT23) {
		aml_rmw(cfg->cpu + CFG7, 0, CFG7_DSU_BIT1);
		if (!WAIT_FOR(!(sys_read32(cfg->cpu + STATUS2) & STATUS2_DSU_BIT23),
			      PCHAN_TIMEOUT_US, k_busy_wait(1))) {
			aml_rmw(cfg->cpu + CFG7, CFG7_DSU_BIT1, 0);
			printk("scp: cluster off: status2 0x%08x\n",
			       sys_read32(cfg->cpu + STATUS2));
			return -ETIMEDOUT;
		}
		aml_rmw(cfg->cpu + CFG7, CFG7_DSU_BIT1, 0);
		k_busy_wait(2);
	}

	old = dsu_pchan_request(dev, DSU_PSTATE_OFF);
	ret = dsu_pchan_ack(dev, old);
	if (ret) {
		return ret;
	}
	k_busy_wait(100);
	aml_rmw(cfg->pwr + CNTL1, CNTL1_DSU_ON, 0);
	aml_rmw(cfg->dsu_reset, DSU_RESET_N_ALL, 0);
	aml_rmw(cfg->pwr + CNTL0, 0, CNTL0_DSU_ISO);
	k_busy_wait(10);
	aml_rmw(cfg->pwr + MEM_PD1, 0, MEM_PD1_DSU);
	aml_rmw(cfg->mem_pd2, 0, MEM_PD2_DSU);

	return 0;
}

static int aml_ap_power_sm1_cluster_on(const struct device *dev, unsigned int cluster)
{
	const struct aml_ap_power_sm1_config *cfg = dev->config;
	uint32_t old;

	if (cluster != 0U) {
		return -EINVAL;
	}

	aml_rmw(cfg->pwr + MEM_PD1, MEM_PD1_DSU, 0);
	aml_rmw(cfg->mem_pd2, MEM_PD2_DSU, 0);
	k_busy_wait(10);
	/* acknowledged once the DSU has power and is out of reset */
	old = dsu_pchan_request(dev, DSU_PSTATE_ON);
	aml_rmw(cfg->dsu_reset, DSU_RESET_N_ALL, 0);
	aml_rmw(cfg->pwr + CNTL0, CNTL0_DSU_ISO, 0);
	k_busy_wait(5);
	aml_rmw(cfg->pwr + CNTL1, 0, CNTL1_DSU_ON);
	aml_rmw(cfg->dsu_reset, 0, DSU_RESET_N_ALL);
	/* cleared at each power-on: nothing shows it survives the cluster being off */
	aml_rmw(cfg->cpu + CFG7, CFG7_TIMER, 0);

	return dsu_pchan_ack(dev, old);
}

static int aml_ap_power_sm1_cpu_restart(const struct device *dev, unsigned int cluster,
					unsigned int cpu)
{
	if (!valid(dev, cluster, cpu)) {
		return -EINVAL;
	}
	cpu_force_off(dev, cpu);

	return aml_ap_power_sm1_cpu_on(dev, cluster, cpu);
}

static void aml_ap_power_sm1_cpus_off(const struct device *dev)
{
	/*
	 * At PSCI SYSTEM_OFF, Linux parks the secondary cores in a WFI loop and BL31 waits in WFI,
	 * none prepared for power-down: the P-channel refuses OFF and they are forced down.
	 */
	for (unsigned int cpu = 0; cpu < SM1_CPUS; cpu++) {
		if (!core_switched_on(dev, cpu) ||
		    (core_idle(dev, cpu) && aml_ap_power_sm1_cpu_off(dev, 0, cpu) == 0)) {
			continue;
		}
		cpu_force_off(dev, cpu);
	}
}

static int aml_ap_power_sm1_init(const struct device *dev)
{
	const struct aml_ap_power_sm1_config *cfg = dev->config;

	/* lets the cores' wake requests reach the M3's NVIC; bit meanings unknown */
	aml_rmw(cfg->cpu + CFG10, 0, CFG10_WAKE);
	/* the cluster is on at start, without a cluster_on */
	aml_rmw(cfg->cpu + CFG7, CFG7_TIMER, 0);

	return aml_ap_power_amlogic_wake_init(dev);
}

static DEVICE_API(aml_ap_power,aml_ap_power_sm1_api) = {
	.cpu_on = aml_ap_power_sm1_cpu_on,
	.cpu_off = aml_ap_power_sm1_cpu_off,
	.cpu_restart = aml_ap_power_sm1_cpu_restart,
	.cpu_powered = aml_ap_power_sm1_cpu_powered,
	.cpus_off = aml_ap_power_sm1_cpus_off,
	.cluster_off = aml_ap_power_sm1_cluster_off,
	.cluster_on = aml_ap_power_sm1_cluster_on,
	.cpu_wake_arm = aml_ap_power_amlogic_cpu_wake_arm,
	.cpu_wake_disarm = aml_ap_power_amlogic_cpu_wake_disarm,
	.cpus_wake_disarm = aml_ap_power_amlogic_cpus_wake_disarm,
};

#define AML_AP_POWER_SM1_DEFINE(inst)                                                              \
	BUILD_ASSERT(DT_INST_PROP_LEN(inst, amlogic_cluster_cpus) == 1 &&                          \
		     DT_INST_PROP_BY_IDX(inst, amlogic_cluster_cpus, 0) == SM1_CPUS,               \
		     "one cluster of four cores");                                                 \
	AML_AP_POWER_AMLOGIC_WAKE_DEFINE(inst)                                                     \
	static const struct aml_ap_power_sm1_config aml_ap_power_sm1_config_##inst = {             \
		.topology = AML_AP_POWER_AMLOGIC_TOPOLOGY(inst),                                   \
		.pwr = DT_INST_REG_ADDR_BY_NAME(inst, pwr),                                        \
		.mem_pd2 = DT_INST_REG_ADDR_BY_NAME(inst, mem_pd2),                                \
		.reset = DT_INST_REG_ADDR_BY_NAME(inst, reset),                                    \
		.cpu = DT_INST_REG_ADDR_BY_NAME(inst, cpu),                                        \
		.warm = DT_INST_REG_ADDR_BY_NAME(inst, warm),                                      \
		.dsu_reset = DT_INST_REG_ADDR_BY_NAME(inst, cluster_reset),                        \
	};                                                                                         \
	DEVICE_DT_INST_DEFINE(inst, aml_ap_power_sm1_init, NULL,                                   \
			      AML_AP_POWER_AMLOGIC_WAKE_DATA(inst),                                \
			      &aml_ap_power_sm1_config_##inst, PRE_KERNEL_1,                       \
			      CONFIG_AML_AP_POWER_INIT_PRIORITY, &aml_ap_power_sm1_api);

DT_INST_FOREACH_STATUS_OKAY(AML_AP_POWER_SM1_DEFINE)
