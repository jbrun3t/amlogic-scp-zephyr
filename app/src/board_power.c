/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Board supplies and standby VDDEE of the amlogic,scp-standby node.
 */
#include <zephyr/drivers/regulator.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include "scp.h"

#define SUPPLY(node, prop, idx) DEVICE_DT_GET(DT_PHANDLE_BY_IDX(node, prop, idx)),
#define SUPPLIES(prop)                                                                             \
	{ IF_ENABLED(DT_NODE_HAS_PROP(STANDBY_NODE, prop),                                         \
		     (DT_FOREACH_PROP_ELEM(STANDBY_NODE, prop, SUPPLY))) }

static const struct device *const supplies[] = SUPPLIES(supplies);
static const struct device *const cpu_supplies[] = SUPPLIES(cpu_supplies);

BUILD_ASSERT(ARRAY_SIZE(cpu_supplies) <= SCP_MAX_CLUSTERS, "one cluster supply per cluster");

struct vddee {
	const struct device *dev;
	int32_t standby_uv;
	int32_t uv;	/* outside standby: the regulator's initial voltage */
};

#define VDDEE(node)                                                                                \
	{ DEVICE_DT_GET(DT_PHANDLE(node, vddee_supply)), DT_PROP(node, vddee_standby_microvolt),   \
	  DT_PROP(DT_PHANDLE(node, vddee_supply), regulator_init_microvolt) }

static const struct vddee vddee[] = {
	IF_ENABLED(DT_NODE_HAS_PROP(STANDBY_NODE, vddee_supply), (VDDEE(STANDBY_NODE)))
};

static void supply_set(const struct device *supply, bool on)
{
	int ret = on ? regulator_enable(supply) : regulator_disable(supply);

	if (ret != 0) {
		printk("scp: supply %s %s: %d\n", supply->name, on ? "on" : "off", ret);
	}
}

static void vddee_set(const struct vddee *rail, int32_t uv)
{
	int ret = regulator_set_voltage(rail->dev, uv, uv);

	if (ret != 0) {
		printk("scp: supply %s %d uV: %d\n", rail->dev->name, uv, ret);
	}
}

void scp_board_cpu_supply(unsigned int cluster, bool on)
{
	if (cluster < ARRAY_SIZE(cpu_supplies)) {
		supply_set(cpu_supplies[cluster], on);
	}
}

void scp_board_standby_enter(void)
{
	for (size_t i = ARRAY_SIZE(supplies); i > 0U; i--) {
		supply_set(supplies[i - 1U], false);
	}
	for (unsigned int cl = 0; cl < aml_ap_power_num_clusters(SCP_AML_AP_POWER); cl++) {
		scp_board_cpu_supply(cl, false);
	}
	for (size_t i = 0U; i < ARRAY_SIZE(vddee); i++) {
		vddee_set(&vddee[i], vddee[i].standby_uv);
	}
}

void scp_board_standby_leave(void)
{
	for (size_t i = 0U; i < ARRAY_SIZE(vddee); i++) {
		vddee_set(&vddee[i], vddee[i].uv);
	}
	for (unsigned int cl = 0; cl < aml_ap_power_num_clusters(SCP_AML_AP_POWER); cl++) {
		scp_board_cpu_supply(cl, true);
	}
	for (size_t i = 0U; i < ARRAY_SIZE(supplies); i++) {
		supply_set(supplies[i], true);
	}
}
