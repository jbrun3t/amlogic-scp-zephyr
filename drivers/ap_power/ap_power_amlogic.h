/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef ZEPHYR_DRIVERS_AP_POWER_AP_POWER_AMLOGIC_H_
#define ZEPHYR_DRIVERS_AP_POWER_AP_POWER_AMLOGIC_H_

#include <zephyr/devicetree.h>
#include <zephyr/drivers/ap_power.h>

/* struct ap_power_topology of an instance, from its amlogic,cluster-cpus */
#define AP_POWER_AMLOGIC_TOPOLOGY(inst)                                                            \
	{                                                                                          \
		.cluster_cpus = (const uint8_t[])DT_INST_PROP(inst, amlogic_cluster_cpus),         \
		.num_clusters = DT_INST_PROP_LEN(inst, amlogic_cluster_cpus),                      \
	}

#endif /* ZEPHYR_DRIVERS_AP_POWER_AP_POWER_AMLOGIC_H_ */
