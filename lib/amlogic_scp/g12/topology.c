/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 */
#include "g12_soc.h"

unsigned int aml_num_clusters(void)
{
	return g12_soc.num_clusters;
}

unsigned int aml_cluster_cpus(unsigned int cluster)
{
	return cluster < g12_soc.num_clusters ? g12_soc.cluster_cpus[cluster] : 0U;
}
