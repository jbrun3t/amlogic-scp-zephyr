/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Power control of the application processor (AP) cores and clusters, as the system control
 * processor drives it. Clusters and CPUs are numbered as in the MPIDR the AP firmware reports.
 */
#ifndef ZEPHYR_INCLUDE_DRIVERS_AP_POWER_H_
#define ZEPHYR_INCLUDE_DRIVERS_AP_POWER_H_

#include <stdbool.h>
#include <stdint.h>
#include <zephyr/device.h>

/* Clusters and their CPU counts: the first member of the config of every AP power driver */
struct ap_power_topology {
	const uint8_t *cluster_cpus;
	uint8_t num_clusters;
};

__subsystem struct ap_power_driver_api {
	int (*cpu_on)(const struct device *dev, unsigned int cluster, unsigned int cpu);
	int (*cpu_off)(const struct device *dev, unsigned int cluster, unsigned int cpu);
	int (*cpu_restart)(const struct device *dev, unsigned int cluster, unsigned int cpu);
	bool (*cpu_powered)(const struct device *dev, unsigned int cluster, unsigned int cpu);
	void (*cpus_off)(const struct device *dev);
	int (*cluster_off)(const struct device *dev, unsigned int cluster);
	int (*cluster_on)(const struct device *dev, unsigned int cluster);
};

/* Clusters of the SoC. */
static inline unsigned int ap_power_num_clusters(const struct device *dev)
{
	return ((const struct ap_power_topology *)dev->config)->num_clusters;
}

/* CPUs of a cluster; 0 for a cluster the SoC does not have. */
static inline unsigned int ap_power_cluster_cpus(const struct device *dev, unsigned int cluster)
{
	const struct ap_power_topology *topo = dev->config;

	return cluster < topo->num_clusters ? topo->cluster_cpus[cluster] : 0U;
}

/* Power a CPU up, from reset to the BootROM warm entry; 0 or -errno. */
static inline int ap_power_cpu_on(const struct device *dev, unsigned int cluster, unsigned int cpu)
{
	return DEVICE_API_GET(ap_power, dev)->cpu_on(dev, cluster, cpu);
}

/* Wait for a CPU to idle in WFI, then power it down; 0 or -errno. */
static inline int ap_power_cpu_off(const struct device *dev, unsigned int cluster,
				   unsigned int cpu)
{
	return DEVICE_API_GET(ap_power, dev)->cpu_off(dev, cluster, cpu);
}

/* Power a CPU down without its agreement, then up from reset; 0 or -errno. */
static inline int ap_power_cpu_restart(const struct device *dev, unsigned int cluster,
				       unsigned int cpu)
{
	return DEVICE_API_GET(ap_power, dev)->cpu_restart(dev, cluster, cpu);
}

/* Whether a CPU has power. */
static inline bool ap_power_cpu_powered(const struct device *dev, unsigned int cluster,
					unsigned int cpu)
{
	return DEVICE_API_GET(ap_power, dev)->cpu_powered(dev, cluster, cpu);
}

/* Power down every CPU still on, without its agreement if it did not prepare for it. */
static inline void ap_power_cpus_off(const struct device *dev)
{
	DEVICE_API_GET(ap_power, dev)->cpus_off(dev);
}

/* Power a cluster's shared logic and caches down, every CPU of it off; 0 or -errno. */
static inline int ap_power_cluster_off(const struct device *dev, unsigned int cluster)
{
	return DEVICE_API_GET(ap_power, dev)->cluster_off(dev, cluster);
}

/* Power a cluster back up, before its first CPU; 0 or -errno. */
static inline int ap_power_cluster_on(const struct device *dev, unsigned int cluster)
{
	return DEVICE_API_GET(ap_power, dev)->cluster_on(dev, cluster);
}

#endif /* ZEPHYR_INCLUDE_DRIVERS_AP_POWER_H_ */
