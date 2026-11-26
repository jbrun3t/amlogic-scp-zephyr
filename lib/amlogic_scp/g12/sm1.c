/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * SM1: four Cortex-A55 and their DSU. Values as Amlogic's SM1 BL30 uses them (DMC idle 0x10003314,
 * revision 0x10003a6c).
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
