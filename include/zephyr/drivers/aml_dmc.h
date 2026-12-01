/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * DRAM controller (DMC) operations of system suspend, as the system control processor drives
 * them.
 */
#ifndef ZEPHYR_INCLUDE_DRIVERS_AML_DMC_H_
#define ZEPHYR_INCLUDE_DRIVERS_AML_DMC_H_

#include <zephyr/device.h>

__subsystem struct aml_dmc_driver_api {
	int (*suspend)(const struct device *dev);
	int (*resume)(const struct device *dev);
};

/* Put the DRAM in self-refresh, no master left to use it; 0 or -errno. */
static inline int aml_dmc_suspend(const struct device *dev)
{
	return DEVICE_API_GET(aml_dmc, dev)->suspend(dev);
}

/* Bring the DRAM out of self-refresh; 0 or -errno. */
static inline int aml_dmc_resume(const struct device *dev)
{
	return DEVICE_API_GET(aml_dmc, dev)->resume(dev);
}

#endif /* ZEPHYR_INCLUDE_DRIVERS_AML_DMC_H_ */
