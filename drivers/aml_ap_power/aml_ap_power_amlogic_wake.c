/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * Wake lines: the NVIC interrupt of a CPU asserts while the CPU is powered down with an interrupt
 * pending for it in the GIC; it also asserts while the CPU runs, so a line is enabled only while
 * its CPU is down and armed. Its first firing masks it and queues the CPU's power-on on the
 * system work queue, where the power requests of BL31 also run, one at a time.
 */
#include <cmsis_core.h>
#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/irq.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include "aml_ap_power_amlogic.h"

static struct aml_ap_power_amlogic_wake_line *line_of(const struct device *dev,
						      unsigned int cluster, unsigned int cpu)
{
	struct aml_ap_power_amlogic_wake *wake = dev->data;

	for (unsigned int i = 0; wake != NULL && i < wake->num_lines; i++) {
		if (wake->lines[i].cluster == cluster && wake->lines[i].cpu == cpu) {
			return &wake->lines[i];
		}
	}

	return NULL;
}

static void power_on(struct k_work *work)
{
	struct aml_ap_power_amlogic_wake_line *line =
		CONTAINER_OF(work, struct aml_ap_power_amlogic_wake_line, power_on);
	int ret = aml_ap_power_cpu_on(line->dev, line->cluster, line->cpu);

	if (ret != 0) {
		printk("scp: cpu%u.%u wake: power on failed: %d\n", line->cluster, line->cpu, ret);
	}
}

void aml_ap_power_amlogic_wake_isr(const void *arg)
{
	struct aml_ap_power_amlogic_wake_line *line = (struct aml_ap_power_amlogic_wake_line *)arg;

	irq_disable(line->irq);
	k_work_submit(&line->power_on);
}

int aml_ap_power_amlogic_wake_init(const struct device *dev)
{
	struct aml_ap_power_amlogic_wake *wake = dev->data;
	unsigned int i = 0;

	if (wake == NULL) {
		return 0;
	}

	for (unsigned int cl = 0; cl < aml_ap_power_num_clusters(dev); cl++) {
		for (unsigned int cpu = 0; cpu < aml_ap_power_cluster_cpus(dev, cl); cpu++) {
			struct aml_ap_power_amlogic_wake_line *line = &wake->lines[i++];

			line->dev = dev;
			line->cluster = cl;
			line->cpu = cpu;
			k_work_init(&line->power_on, power_on);
		}
	}
	wake->irq_config();

	return 0;
}

int aml_ap_power_amlogic_cpu_wake_arm(const struct device *dev, unsigned int cluster,
				      unsigned int cpu)
{
	struct aml_ap_power_amlogic_wake_line *line;

	if (dev->data == NULL) {
		return -ENOSYS;
	}
	line = line_of(dev, cluster, cpu);
	if (line == NULL) {
		return -EINVAL;
	}

	/* drop what the line latched before; a wake-up pending now pends it again at once */
	NVIC_ClearPendingIRQ((IRQn_Type)line->irq);
	irq_enable(line->irq);

	return 0;
}

void aml_ap_power_amlogic_cpu_wake_disarm(const struct device *dev, unsigned int cluster,
					  unsigned int cpu)
{
	struct aml_ap_power_amlogic_wake_line *line = line_of(dev, cluster, cpu);

	if (line != NULL) {
		irq_disable(line->irq);
		k_work_cancel(&line->power_on);
	}
}

void aml_ap_power_amlogic_cpus_wake_disarm(const struct device *dev)
{
	struct aml_ap_power_amlogic_wake *wake = dev->data;

	for (unsigned int i = 0; wake != NULL && i < wake->num_lines; i++) {
		irq_disable(wake->lines[i].irq);
		k_work_cancel(&wake->lines[i].power_on);
	}
}
