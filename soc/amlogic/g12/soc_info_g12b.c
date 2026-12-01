/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * G12B. Values as Amlogic's G12B BL30 uses them (revision 0x100043b8, package 0x10001320, thermal
 * 0x10002afa).
 */
#include "soc_info.h"

const struct g12_soc_info g12_soc_info = {
	.chip_rev_b = 0x11111113,
	.package_swapped = false,
	.thermal_type_required = false,
};
