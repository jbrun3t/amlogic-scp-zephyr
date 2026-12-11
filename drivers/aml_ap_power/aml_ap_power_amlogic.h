/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef ZEPHYR_DRIVERS_AML_AP_POWER_AML_AP_POWER_AMLOGIC_H_
#define ZEPHYR_DRIVERS_AML_AP_POWER_AML_AP_POWER_AMLOGIC_H_

#include <stdint.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/aml_ap_power.h>
#include <zephyr/irq.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

/* struct aml_ap_power_topology of an instance, from its amlogic,cluster-cpus */
#define AML_AP_POWER_AMLOGIC_TOPOLOGY(inst)                                                        \
	{                                                                                          \
		.cluster_cpus = (const uint8_t[])DT_INST_PROP(inst, amlogic_cluster_cpus),         \
		.num_clusters = DT_INST_PROP_LEN(inst, amlogic_cluster_cpus),                      \
	}

/*
 * Wake lines (aml_ap_power_amlogic_wake.c), for any driver: it defines them with
 * AML_AP_POWER_AMLOGIC_WAKE_DEFINE(), passes AML_AP_POWER_AMLOGIC_WAKE_DATA() as its data, calls
 * aml_ap_power_amlogic_wake_init() from its init and puts the aml_ap_power_amlogic_*wake*
 * operations in its API. An instance without interrupts has none.
 */
struct aml_ap_power_amlogic_wake_line {
	struct k_work power_on;
	const struct device *dev;
	uint8_t irq;
	uint8_t cluster;
	uint8_t cpu;
};

struct aml_ap_power_amlogic_wake {
	/* one per CPU, in the order of amlogic,cluster-cpus */
	struct aml_ap_power_amlogic_wake_line *lines;
	uint8_t num_lines;
	void (*irq_config)(void);
};

void aml_ap_power_amlogic_wake_isr(const void *arg);
int aml_ap_power_amlogic_wake_init(const struct device *dev);
int aml_ap_power_amlogic_cpu_wake_arm(const struct device *dev, unsigned int cluster,
				      unsigned int cpu);
void aml_ap_power_amlogic_cpu_wake_disarm(const struct device *dev, unsigned int cluster,
					  unsigned int cpu);
void aml_ap_power_amlogic_cpus_wake_disarm(const struct device *dev);

#define AML_AP_POWER_AMLOGIC_WAKE_LINE(i, inst) { .irq = DT_INST_IRQN_BY_IDX(inst, i) }

#define AML_AP_POWER_AMLOGIC_WAKE_CONNECT(i, inst)                                                 \
	IRQ_CONNECT(DT_INST_IRQN_BY_IDX(inst, i), DT_INST_IRQ_BY_IDX(inst, i, priority),           \
		    aml_ap_power_amlogic_wake_isr, &aml_ap_power_amlogic_wake_lines_##inst[i], 0);

#define AML_AP_POWER_AMLOGIC_WAKE_DEFINE_LINES(inst)                                               \
	BUILD_ASSERT(DT_NUM_IRQS(DT_DRV_INST(inst)) ==                                             \
		     (DT_INST_FOREACH_PROP_ELEM_SEP(inst, amlogic_cluster_cpus, DT_PROP_BY_IDX,    \
						    (+))),                                         \
		     "one interrupt per CPU");                                                     \
	static struct aml_ap_power_amlogic_wake_line                                               \
		aml_ap_power_amlogic_wake_lines_##inst[] = {                                       \
			LISTIFY(DT_NUM_IRQS(DT_DRV_INST(inst)), AML_AP_POWER_AMLOGIC_WAKE_LINE,    \
				(,), inst)                                                         \
	};                                                                                         \
	static void aml_ap_power_amlogic_wake_irq_config_##inst(void)                              \
	{                                                                                          \
		LISTIFY(DT_NUM_IRQS(DT_DRV_INST(inst)), AML_AP_POWER_AMLOGIC_WAKE_CONNECT, (),     \
			inst)                                                                      \
	}                                                                                          \
	static struct aml_ap_power_amlogic_wake aml_ap_power_amlogic_wake_##inst = {               \
		.lines = aml_ap_power_amlogic_wake_lines_##inst,                                   \
		.num_lines = ARRAY_SIZE(aml_ap_power_amlogic_wake_lines_##inst),                   \
		.irq_config = aml_ap_power_amlogic_wake_irq_config_##inst,                         \
	};

/* The wake lines of an instance, if its node has interrupts */
#define AML_AP_POWER_AMLOGIC_WAKE_DEFINE(inst)                                                     \
	IF_ENABLED(DT_INST_NODE_HAS_PROP(inst, interrupts),                                        \
		   (AML_AP_POWER_AMLOGIC_WAKE_DEFINE_LINES(inst)))

/* The data of an instance: its wake lines, or NULL */
#define AML_AP_POWER_AMLOGIC_WAKE_DATA(inst)                                                       \
	COND_CODE_1(DT_INST_NODE_HAS_PROP(inst, interrupts),                                       \
		    (&aml_ap_power_amlogic_wake_##inst), (NULL))

#endif /* ZEPHYR_DRIVERS_AML_AP_POWER_AML_AP_POWER_AMLOGIC_H_ */
