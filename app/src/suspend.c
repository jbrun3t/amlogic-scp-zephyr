/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 */
#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/drivers/clock_control.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/reboot.h>
#include <zephyr/sys/printk.h>

#include "scp.h"

struct clock {
	const struct device *dev;
	clock_control_subsys_t id;
};

#define CLOCK(node, prop, idx)                                                                     \
	{ DEVICE_DT_GET(DT_PHANDLE_BY_IDX(node, prop, idx)),                                       \
	  (clock_control_subsys_t)DT_PHA_BY_IDX(node, prop, idx, id) },
#define CLOCKS(prop)                                                                               \
	{ IF_ENABLED(DT_NODE_HAS_PROP(STANDBY_NODE, prop),                                         \
		     (DT_FOREACH_PROP_ELEM(STANDBY_NODE, prop, CLOCK))) }

static const struct clock cpu_park_clocks[] = CLOCKS(cpu_park_clocks);
static const struct clock cpu_clocks[] = CLOCKS(cpu_clocks);
static const struct clock bus_clocks[] = CLOCKS(bus_clocks);

static void clocks_off(const struct clock *clocks, size_t n)
{
	for (size_t i = 0; i < n; i++) {
		int ret = clock_control_off(clocks[i].dev, clocks[i].id);

		if (ret != 0) {
			printk("scp: suspend: clock %u off: %d\n", (unsigned int)(uintptr_t)clocks[i].id,
			       ret);
		}
	}
}

/* Restart in reverse order; 0 or the first error */
static int clocks_on(const struct clock *clocks, size_t n)
{
	int ret = 0;

	for (size_t i = n; i > 0; i--) {
		int err = clock_control_on(clocks[i - 1].dev, clocks[i - 1].id);

		if (err != 0 && ret == 0) {
			ret = err;
		}
	}

	return ret;
}

/*
 * System suspend to RAM: the last AP core, prepared for power-down by BL31 (caches flushed to the
 * point of coherency, L3 or L2 included), is powered down, then every cluster, the requesting
 * core's last, with their PLLs (cpu-clocks of the standby node) and supplies; the DRAM goes to
 * self-refresh and the SCP waits for a wake source on the 24 MHz crystal, the clk81 PLL
 * (bus-clocks) stopped. The clusters then come back up and the core resumes at BL31's warm entry.
 * Linux has taken the other cores down already. Where a core must not restart on a clock whose
 * PLL has just restarted, its clock (cpu-park-clocks) leaves the PLLs first and returns to its
 * rate last, the core running.
 *
 * A step that fails wakes the system at once: what is down comes back up and the core resumes, as
 * from a wake source. A core that does not power down cleanly is reset into its warm entry.
 */
void scp_sys_suspend(unsigned int cluster, unsigned int cpu)
{
	bool down[SCP_MAX_CLUSTERS] = { false };
	unsigned int clusters = aml_ap_power_num_clusters(SCP_AML_AP_POWER);
	const char *wake;
	int ret;

	/* only the system wake sources end the suspend */
	aml_ap_power_cpus_wake_disarm(SCP_AML_AP_POWER);
	ret = aml_ap_power_cpu_off(SCP_AML_AP_POWER, cluster, cpu);
	if (ret) {
		printk("scp: suspend: cpu%u.%u power down failed: %d, restart\n", cluster, cpu,
		       ret);
		ret = aml_ap_power_cpu_restart(SCP_AML_AP_POWER, cluster, cpu);
		goto out;
	}
	clocks_off(cpu_park_clocks, ARRAY_SIZE(cpu_park_clocks));
	for (unsigned int i = 1; i <= clusters; i++) {
		unsigned int cl = (cluster + i) % clusters;

		ret = aml_ap_power_cluster_off(SCP_AML_AP_POWER, cl);
		if (ret) {
			printk("scp: suspend: cluster%u power down failed: %d, wake\n", cl, ret);
			goto wake_clusters;
		}
		down[cl] = true;
	}
	clocks_off(cpu_clocks, ARRAY_SIZE(cpu_clocks));
	for (unsigned int cl = 0; cl < clusters; cl++) {
		scp_board_cpu_supply(cl, false);
	}
	ret = SCP_HAS_AML_DMC ? aml_dmc_suspend(SCP_AML_DMC) : -ENOTSUP;
	if (ret) {
		printk("scp: suspend: dram self-refresh failed: %d, wake\n", ret);
		goto wake_plls;
	}

	printk("scp: suspended (dram self-refresh)\n");
	clocks_off(bus_clocks, ARRAY_SIZE(bus_clocks));
	wake = scp_wait_wake(false);
	if (clocks_on(bus_clocks, ARRAY_SIZE(bus_clocks)) != 0) {
		printk("scp: resume: clk81 pll failed, reset\n");
		sys_reboot(SYS_REBOOT_COLD);
	}
	printk("scp: wake: %s\n", wake);
	if (!SCP_HAS_AML_DMC || aml_dmc_resume(SCP_AML_DMC) != 0) {
		printk("scp: resume: dram failed, reset\n");
		sys_reboot(SYS_REBOOT_COLD);
	}
wake_plls:
	for (unsigned int cl = 0; cl < clusters; cl++) {
		scp_board_cpu_supply(cl, true);
	}
	if (clocks_on(cpu_clocks, ARRAY_SIZE(cpu_clocks)) != 0) {
		printk("scp: resume: pll failed, reset\n");
		sys_reboot(SYS_REBOOT_COLD);
	}
wake_clusters:
	for (unsigned int cl = 0; cl < clusters; cl++) {
		if (down[cl] && aml_ap_power_cluster_on(SCP_AML_AP_POWER, cl)) {
			printk("scp: resume: cluster%u power up failed\n", cl);
		}
	}
	ret = aml_ap_power_cpu_on(SCP_AML_AP_POWER, cluster, cpu);
	if (clocks_on(cpu_park_clocks, ARRAY_SIZE(cpu_park_clocks)) != 0) {
		printk("scp: resume: cpu clock not restored\n");
	}
out:
	if (ret) {
		printk("scp: resume: cpu%u.%u power up failed: %d\n", cluster, cpu, ret);
	}
}
