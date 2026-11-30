/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * SM1 (four Cortex-A55 and their DSU) and G12A (four Cortex-A53). Values as Amlogic's BL30, one
 * image for both, uses them on either SoC (g12a_v1.1.3379: DMC idle 0x10003314, revision
 * 0x10003a6c; g12a_v1.1.3390: DMC idle 0x10003438, revision 0x10004254, package 0x100012d4,
 * thermal 0x100029c6).
 */
#include "g12_soc.h"
#include "sm1.h"

const struct g12_soc_data g12_soc = {
	.num_clusters = 1,
	.cluster_cpus = { SM1_CPUS },
	.dmc_chan_idle = 0x0fffffff,
	.chip_rev_b = 0x11113111,
	.package_swapped = true,
	.thermal_type_required = true,
};
