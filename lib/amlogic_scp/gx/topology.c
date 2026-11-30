/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 */
#include "aml_power.h"

/* GXBB and GXL: one cluster of four Cortex-A53 */
unsigned int aml_num_clusters(void)
{
	return 1;
}

unsigned int aml_cluster_cpus(unsigned int cluster)
{
	return cluster == 0U ? 4U : 0U;
}
