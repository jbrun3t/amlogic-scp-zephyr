/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * G12B: two Cortex-A53 (cluster 0) and four Cortex-A73 (cluster 1). Values as Amlogic's G12B BL30
 * uses them (DMC idle 0x10003648, revision 0x100043b8, package 0x10001320, thermal 0x10002afa).
 */
#include "g12_soc.h"

const struct g12_soc_data g12_soc = {
	.num_clusters = 2,
	.cluster_cpus = { 2, 4 },
	.dmc_chan_idle = 0xffffffff,
	.chip_rev_b = 0x11111113,
	.package_swapped = false,
	.thermal_type_required = false,
};
