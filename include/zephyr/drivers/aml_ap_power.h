/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Power control of the application processor (AP) cores and clusters, as the system control
 * processor drives it. Clusters and CPUs are numbered as in the MPIDR the AP firmware reports.
 */
#ifndef ZEPHYR_INCLUDE_DRIVERS_AML_AP_POWER_H_
#define ZEPHYR_INCLUDE_DRIVERS_AML_AP_POWER_H_

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <zephyr/device.h>

/* Clusters and their CPU counts: the first member of the config of every AP power driver */
struct aml_ap_power_topology {
	const uint8_t *cluster_cpus;
	uint8_t num_clusters;
};

__subsystem struct aml_ap_power_driver_api {
	int (*cpu_on)(const struct device *dev, unsigned int cluster, unsigned int cpu);
	int (*cpu_off)(const struct device *dev, unsigned int cluster, unsigned int cpu);
	int (*cpu_restart)(const struct device *dev, unsigned int cluster, unsigned int cpu);
	bool (*cpu_powered)(const struct device *dev, unsigned int cluster, unsigned int cpu);
	void (*cpus_off)(const struct device *dev);
	int (*cluster_off)(const struct device *dev, unsigned int cluster);
	int (*cluster_on)(const struct device *dev, unsigned int cluster);
	/* optional */
	void (*boot_cpu_prepare)(const struct device *dev);
	int (*cpu_wake_arm)(const struct device *dev, unsigned int cluster, unsigned int cpu);
	void (*cpu_wake_disarm)(const struct device *dev, unsigned int cluster, unsigned int cpu);
	void (*cpus_wake_disarm)(const struct device *dev);
};

/* Clusters of the SoC. */
static inline unsigned int aml_ap_power_num_clusters(const struct device *dev)
{
	return ((const struct aml_ap_power_topology *)dev->config)->num_clusters;
}

/* CPUs of a cluster; 0 for a cluster the SoC does not have. */
static inline unsigned int aml_ap_power_cluster_cpus(const struct device *dev,
						     unsigned int cluster)
{
	const struct aml_ap_power_topology *topo = dev->config;

	return cluster < topo->num_clusters ? topo->cluster_cpus[cluster] : 0U;
}

/* Power a CPU up, from reset to the BootROM warm entry; 0 or -errno. */
static inline int aml_ap_power_cpu_on(const struct device *dev, unsigned int cluster,
				      unsigned int cpu)
{
	return DEVICE_API_GET(aml_ap_power, dev)->cpu_on(dev, cluster, cpu);
}

/* Wait for a CPU to idle in WFI, then power it down; 0 or -errno. */
static inline int aml_ap_power_cpu_off(const struct device *dev, unsigned int cluster,
				       unsigned int cpu)
{
	return DEVICE_API_GET(aml_ap_power, dev)->cpu_off(dev, cluster, cpu);
}

/* Power a CPU down without its agreement, then up from reset; 0 or -errno. */
static inline int aml_ap_power_cpu_restart(const struct device *dev, unsigned int cluster,
					   unsigned int cpu)
{
	return DEVICE_API_GET(aml_ap_power, dev)->cpu_restart(dev, cluster, cpu);
}

/* Whether a CPU has power. */
static inline bool aml_ap_power_cpu_powered(const struct device *dev, unsigned int cluster,
					    unsigned int cpu)
{
	return DEVICE_API_GET(aml_ap_power, dev)->cpu_powered(dev, cluster, cpu);
}

/* Power down every CPU still on, without its agreement if it did not prepare for it. */
static inline void aml_ap_power_cpus_off(const struct device *dev)
{
	DEVICE_API_GET(aml_ap_power, dev)->cpus_off(dev);
}

/* Power a cluster's shared logic and caches down, every CPU of it off; 0 or -errno. */
static inline int aml_ap_power_cluster_off(const struct device *dev, unsigned int cluster)
{
	return DEVICE_API_GET(aml_ap_power, dev)->cluster_off(dev, cluster);
}

/* Power a cluster back up, before its first CPU; 0 or -errno. */
static inline int aml_ap_power_cluster_on(const struct device *dev, unsigned int cluster)
{
	return DEVICE_API_GET(aml_ap_power, dev)->cluster_on(dev, cluster);
}

/*
 * Give the boot CPU what the BootROM needs to run on it after a SoC reset that leaves the AP
 * power controls as they are. For sys_arch_reboot(): it uses no kernel service, the system clock
 * stopped. -ENOSYS where the SoC needs nothing.
 */
static inline int aml_ap_power_boot_cpu_prepare(const struct device *dev)
{
	const struct aml_ap_power_driver_api *api = DEVICE_API_GET(aml_ap_power, dev);

	if (api->boot_cpu_prepare == NULL) {
		return -ENOSYS;
	}
	api->boot_cpu_prepare(dev);

	return 0;
}

/*
 * Arm the wake line of a CPU just powered down: its next interrupt masks the line and powers it
 * on from the system work queue. A CPU powered on otherwise must be disarmed first. 0, -EINVAL,
 * or -ENOSYS where the controller has no wake lines.
 */
static inline int aml_ap_power_cpu_wake_arm(const struct device *dev, unsigned int cluster,
					    unsigned int cpu)
{
	const struct aml_ap_power_driver_api *api = DEVICE_API_GET(aml_ap_power, dev);

	if (api->cpu_wake_arm == NULL) {
		return -ENOSYS;
	}

	return api->cpu_wake_arm(dev, cluster, cpu);
}

/* Mask a CPU's wake line and drop the power-on it may have queued. */
static inline void aml_ap_power_cpu_wake_disarm(const struct device *dev, unsigned int cluster,
						unsigned int cpu)
{
	const struct aml_ap_power_driver_api *api = DEVICE_API_GET(aml_ap_power, dev);

	if (api->cpu_wake_disarm != NULL) {
		api->cpu_wake_disarm(dev, cluster, cpu);
	}
}

/* Mask every wake line and drop the power-ons they may have queued. */
static inline void aml_ap_power_cpus_wake_disarm(const struct device *dev)
{
	const struct aml_ap_power_driver_api *api = DEVICE_API_GET(aml_ap_power, dev);

	if (api->cpus_wake_disarm != NULL) {
		api->cpus_wake_disarm(dev);
	}
}

#endif /* ZEPHYR_INCLUDE_DRIVERS_AML_AP_POWER_H_ */
