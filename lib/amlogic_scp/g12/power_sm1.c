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
#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#include "aml_io.h"
#include "aml_power.h"
#include "sm1.h"

#define AO_RTI_PWR_SYS_CPU_MEM_PD2	0xff800080
#define AO_RTI_PWR_SYS_CPU_CNTL0	0xff8000e0
#define AO_RTI_PWR_SYS_CPU_CNTL1	0xff8000e4
#define AO_RTI_PWR_SYS_CPU_MEM_PD0	0xff8000f4
#define AO_RTI_PWR_SYS_CPU_MEM_PD1	0xff8000f8
#define AO_SEC_GP_CFG7			0xff80025c
#define HHI_SYS_CPU_RESET_CNTL		0xff63c160
#define SYS_CPU_CFG1			0xff63464c
#define SYS_CPU_CFG7			0xff634664
#define SYS_CPU_STATUS2			0xff634688
#define SYS_CPU_STATUS3(n)		(0xff63468c + 4 * (n))
#define DSU_RESET_N			0xff64e044	/* Amlogic name unknown */

#define CFG7_PREQ(n)			BIT(12 + (n))
#define CFG7_CORE_ON(n)			BIT(16 + (n))	/* set by Amlogic's BL30 once powered */
#define GP_CFG7_CORE_ON(n)		BIT(8 + (n))
#define CNTL1_SWITCH(n)			(3u << (2 * ((n) + 1)))
#define STATUS_ACCEPT			GENMASK(19, 18)
#define STATUS_DENY			BIT(19)
#define STATUS_STATE			GENMASK(17, 0)
#define STATUS_ON			BIT(8)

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

/* Polls bounded as Amlogic's BL30 bounds them (5000 reads), in time for a slower or faster core */
#define PCHAN_TIMEOUT_US		1000
#define STATE_TIMEOUT_US		1000
#define WFI_TIMEOUT_US			100000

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

static bool pchan_accepted(uint32_t addr, uint32_t mask, uint32_t *status)
{
	*status = sys_read32(addr);
	return (*status & mask) != 0U;
}

/* Wait for the answer to a P-channel request: 0 accepted, -EBUSY denied or -ETIMEDOUT */
static int pchan_wait(uint32_t addr, uint32_t accept, uint32_t deny, uint32_t *status)
{
	if (!WAIT_FOR(pchan_accepted(addr, accept, status), PCHAN_TIMEOUT_US, k_busy_wait(1))) {
		return -ETIMEDOUT;
	}

	return (*status & accept) == deny ? -EBUSY : 0;
}

/* Request a P-channel power state; on denial or time-out the previous state is requested back. */
static int pchan_request(unsigned int cpu, uint32_t pstate)
{
	unsigned int shift = cpu * 8;
	uint32_t old = (sys_read32(SYS_CPU_CFG1) & CFG1_PSTATE(cpu)) >> shift;
	uint32_t st = 0;
	int ret;

	aml_rmw(SYS_CPU_CFG7, CFG7_PREQ(cpu), 0);
	aml_rmw(SYS_CPU_CFG1, CFG1_PSTATE(cpu), pstate << shift);
	aml_rmw(SYS_CPU_CFG7, 0, CFG7_PREQ(cpu));

	ret = pchan_wait(SYS_CPU_STATUS3(cpu), STATUS_ACCEPT, STATUS_DENY, &st);

	aml_rmw(SYS_CPU_CFG7, CFG7_PREQ(cpu), 0);
	if (ret) {
		printk("scp: cpu%u pstate 0x%x %s (status 0x%08x)\n", cpu, pstate,
		       ret == -EBUSY ? "denied" : "timed out", st);
		aml_rmw(SYS_CPU_CFG1, CFG1_PSTATE(cpu), old << shift);
	}

	return ret;
}

static bool core_on(unsigned int cpu)
{
	return sys_read32(SYS_CPU_STATUS3(cpu)) & STATUS_ON;
}

static bool core_idle(unsigned int cpu)
{
	return !(sys_read32(SYS_CPU_STATUS3(cpu)) & STATUS_STATE);
}

bool aml_cpu_powered(unsigned int cluster, unsigned int cpu)
{
	return cluster == 0U && cpu < SM1_CPUS && core_on(cpu);
}

int aml_cpu_on(unsigned int cluster, unsigned int cpu)
{
	unsigned int shift = cpu * 8;
	uint32_t st = 0;
	int ret;

	if (cluster != 0U || cpu >= SM1_CPUS) {
		return -EINVAL;
	}

	aml_rmw(AO_SEC_GP_CFG7, 0, GP_CFG7_CORE_ON(cpu));
	aml_rmw(HHI_SYS_CPU_RESET_CNTL, 0, BIT(cpu));
	/* the P-channel request is acknowledged once the core has power, at the end */
	aml_rmw(SYS_CPU_CFG7, CFG7_PREQ(cpu), 0);
	aml_rmw(SYS_CPU_CFG1, CFG1_PSTATE(cpu), PSTATE_ON << shift);
	aml_rmw(SYS_CPU_CFG7, 0, CFG7_PREQ(cpu));
	aml_rmw(AO_RTI_PWR_SYS_CPU_CNTL1, CNTL1_SWITCH(cpu), 0);
	k_busy_wait(50);
	aml_rmw(AO_RTI_PWR_SYS_CPU_MEM_PD0, mem_pd[cpu].pd0, 0);
	aml_rmw(AO_RTI_PWR_SYS_CPU_MEM_PD1, mem_pd[cpu].pd1, 0);
	k_busy_wait(200);
	aml_rmw(AO_RTI_PWR_SYS_CPU_CNTL0, BIT(cpu), 0);
	k_busy_wait(5);
	aml_rmw(HHI_SYS_CPU_RESET_CNTL, BIT(cpu), 0);
	aml_rmw(SYS_CPU_CFG7, 0, CFG7_CORE_ON(cpu));

	ret = pchan_wait(SYS_CPU_STATUS3(cpu), STATUS_ACCEPT, STATUS_DENY, &st);
	aml_rmw(SYS_CPU_CFG7, CFG7_PREQ(cpu), 0);
	if (ret == 0 && !WAIT_FOR(core_on(cpu), STATE_TIMEOUT_US, k_busy_wait(1))) {
		ret = -ETIMEDOUT;
	}
	if (ret) {
		printk("scp: cpu%u power on failed: %d (status 0x%08x)\n", cpu, ret,
		       sys_read32(SYS_CPU_STATUS3(cpu)));
	}

	return ret;
}

/*
 * Power a core down: reset, isolation, memories, switch. Without a P-channel agreement first, for
 * a core that never prepared for power-down (no CPU_OFF), when its state is lost anyway.
 */
static void cpu_force_off(unsigned int cpu)
{
	aml_rmw(SYS_CPU_CFG7, CFG7_CORE_ON(cpu), 0);
	aml_rmw(HHI_SYS_CPU_RESET_CNTL, 0, BIT(cpu));
	k_busy_wait(5);
	aml_rmw(AO_RTI_PWR_SYS_CPU_CNTL0, 0, BIT(cpu));
	aml_rmw(AO_RTI_PWR_SYS_CPU_MEM_PD0, 0, mem_pd[cpu].pd0);
	aml_rmw(AO_RTI_PWR_SYS_CPU_MEM_PD1, 0, mem_pd[cpu].pd1);
	k_busy_wait(5);
	aml_rmw(AO_RTI_PWR_SYS_CPU_CNTL1, 0, CNTL1_SWITCH(cpu));
	k_busy_wait(10);
	aml_rmw(AO_SEC_GP_CFG7, GP_CFG7_CORE_ON(cpu), 0);
}

int aml_cpu_off(unsigned int cluster, unsigned int cpu)
{
	int ret;

	if (cluster != 0U || cpu >= SM1_CPUS) {
		return -EINVAL;
	}

	if (!WAIT_FOR(core_idle(cpu), WFI_TIMEOUT_US, k_busy_wait(5))) {
		printk("scp: cpu%u not idle (status 0x%08x)\n", cpu,
		       sys_read32(SYS_CPU_STATUS3(cpu)));
		return -ETIMEDOUT;
	}

	ret = pchan_request(cpu, PSTATE_OFF);
	if (ret) {
		return ret;
	}
	k_busy_wait(5);
	cpu_force_off(cpu);

	return 0;
}

/*
 * Request a DSU P-channel power state, as for a core; returns the previous one, requested back if
 * dsu_pchan_ack() sees a denial. The DSU answers on STATUS2.
 */
static uint32_t dsu_pchan_request(uint32_t pstate)
{
	uint32_t old = FIELD_GET(CFG7_DSU_PSTATE, sys_read32(SYS_CPU_CFG7));

	aml_rmw(SYS_CPU_CFG7, CFG7_DSU_PREQ, 0);
	aml_rmw(SYS_CPU_CFG7, CFG7_DSU_PSTATE, FIELD_PREP(CFG7_DSU_PSTATE, pstate));
	aml_rmw(SYS_CPU_CFG7, 0, CFG7_DSU_PREQ);
	return old;
}

static int dsu_pchan_ack(uint32_t old)
{
	uint32_t st = 0;
	int ret;

	ret = pchan_wait(SYS_CPU_STATUS2, STATUS2_DSU_ACCEPT, STATUS2_DSU_DENY, &st);
	if (ret == -EBUSY) {
		aml_rmw(SYS_CPU_CFG7, CFG7_DSU_PSTATE, FIELD_PREP(CFG7_DSU_PSTATE, old));
	}
	aml_rmw(SYS_CPU_CFG7, CFG7_DSU_PREQ, 0);
	if (ret == 0 && !WAIT_FOR(!(sys_read32(SYS_CPU_STATUS2) & STATUS2_DSU_ACCEPT),
				  PCHAN_TIMEOUT_US, k_busy_wait(1))) {
		ret = -ETIMEDOUT;
	}
	if (ret) {
		printk("scp: dsu pstate %s (status2 0x%08x)\n",
		       ret == -EBUSY ? "denied" : "timed out", st);
	}

	return ret;
}

int aml_cluster_off(unsigned int cluster)
{
	uint32_t old;
	int ret;

	if (cluster != 0U) {
		return -EINVAL;
	}
	for (unsigned int cpu = 0; cpu < SM1_CPUS; cpu++) {
		if (!core_idle(cpu)) {
			printk("scp: cluster off: cpu%u on (status 0x%08x)\n", cpu,
			       sys_read32(SYS_CPU_STATUS3(cpu)));
			return -EBUSY;
		}
	}

	while (sys_read32(SYS_CPU_STATUS2) & STATUS2_DSU_BIT23) {
		aml_rmw(SYS_CPU_CFG7, 0, CFG7_DSU_BIT1);
		if (!WAIT_FOR(!(sys_read32(SYS_CPU_STATUS2) & STATUS2_DSU_BIT23),
			      PCHAN_TIMEOUT_US, k_busy_wait(1))) {
			aml_rmw(SYS_CPU_CFG7, CFG7_DSU_BIT1, 0);
			printk("scp: cluster off: status2 0x%08x\n", sys_read32(SYS_CPU_STATUS2));
			return -ETIMEDOUT;
		}
		aml_rmw(SYS_CPU_CFG7, CFG7_DSU_BIT1, 0);
		k_busy_wait(2);
	}

	old = dsu_pchan_request(DSU_PSTATE_OFF);
	ret = dsu_pchan_ack(old);
	if (ret) {
		return ret;
	}
	k_busy_wait(100);
	aml_rmw(AO_RTI_PWR_SYS_CPU_CNTL1, CNTL1_DSU_ON, 0);
	aml_rmw(DSU_RESET_N, DSU_RESET_N_ALL, 0);
	aml_rmw(AO_RTI_PWR_SYS_CPU_CNTL0, 0, CNTL0_DSU_ISO);
	k_busy_wait(10);
	aml_rmw(AO_RTI_PWR_SYS_CPU_MEM_PD1, 0, MEM_PD1_DSU);
	aml_rmw(AO_RTI_PWR_SYS_CPU_MEM_PD2, 0, MEM_PD2_DSU);

	return 0;
}

int aml_cluster_on(unsigned int cluster)
{
	uint32_t old;

	if (cluster != 0U) {
		return -EINVAL;
	}

	aml_rmw(AO_RTI_PWR_SYS_CPU_MEM_PD1, MEM_PD1_DSU, 0);
	aml_rmw(AO_RTI_PWR_SYS_CPU_MEM_PD2, MEM_PD2_DSU, 0);
	k_busy_wait(10);
	/* acknowledged once the DSU has power and is out of reset */
	old = dsu_pchan_request(DSU_PSTATE_ON);
	aml_rmw(DSU_RESET_N, DSU_RESET_N_ALL, 0);
	aml_rmw(AO_RTI_PWR_SYS_CPU_CNTL0, CNTL0_DSU_ISO, 0);
	k_busy_wait(5);
	aml_rmw(AO_RTI_PWR_SYS_CPU_CNTL1, 0, CNTL1_DSU_ON);
	aml_rmw(DSU_RESET_N, 0, DSU_RESET_N_ALL);

	return dsu_pchan_ack(old);
}

int aml_cpu_restart(unsigned int cluster, unsigned int cpu)
{
	if (cluster != 0U || cpu >= SM1_CPUS) {
		return -EINVAL;
	}
	cpu_force_off(cpu);

	return aml_cpu_on(cluster, cpu);
}

void aml_cpus_off(void)
{
	/*
	 * At PSCI SYSTEM_OFF, Linux parks the secondary cores in a WFI loop and BL31 waits in WFI,
	 * none prepared for power-down: the P-channel refuses OFF and they are forced down.
	 */
	for (unsigned int cpu = 0; cpu < SM1_CPUS; cpu++) {
		if (!core_on(cpu) || (core_idle(cpu) && aml_cpu_off(0, cpu) == 0)) {
			continue;
		}
		cpu_force_off(cpu);
	}
}
