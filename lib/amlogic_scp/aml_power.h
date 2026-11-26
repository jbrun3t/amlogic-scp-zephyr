/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Power control of the application processors and the DRAM, as the system control
 * processor drives them. Clusters and CPUs are numbered as in the MPIDR the AP firmware reports.
 */
#ifndef ZEPHYR_LIB_AMLOGIC_SCP_AML_POWER_H_
#define ZEPHYR_LIB_AMLOGIC_SCP_AML_POWER_H_

#include <stdbool.h>

/* Most clusters of any Amlogic SoC: G12B has two */
#define AML_MAX_CLUSTERS	2

/* Clusters of the SoC, and CPUs of a cluster. */
unsigned int aml_num_clusters(void);
unsigned int aml_cluster_cpus(unsigned int cluster);

/* Power a CPU up, from reset to the BootROM warm entry; 0 or -errno. */
int aml_cpu_on(unsigned int cluster, unsigned int cpu);
/* Wait for a CPU to idle in WFI, then power it down; 0 or -errno. */
int aml_cpu_off(unsigned int cluster, unsigned int cpu);
/* Power a CPU down without its agreement, then up from reset; 0 or -errno. */
int aml_cpu_restart(unsigned int cluster, unsigned int cpu);
/* Whether a CPU has power. */
bool aml_cpu_powered(unsigned int cluster, unsigned int cpu);
/* Power down every CPU still on, without its agreement if it did not prepare for it. */
void aml_cpus_off(void);

/* Power a cluster's shared logic and caches down, every CPU of it off; 0 or -errno. */
int aml_cluster_off(unsigned int cluster);
/* Power a cluster back up, before its first CPU; 0 or -errno. */
int aml_cluster_on(unsigned int cluster);

/* Put the DRAM in self-refresh, no master left to use it; 0 or -errno. */
int aml_dram_suspend(void);
/* Bring the DRAM out of self-refresh; 0 or -errno. */
int aml_dram_resume(void);

#endif /* ZEPHYR_LIB_AMLOGIC_SCP_AML_POWER_H_ */
