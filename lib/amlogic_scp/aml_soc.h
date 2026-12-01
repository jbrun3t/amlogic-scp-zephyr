/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * SoC services the system control processor offers the application processors.
 */
#ifndef ZEPHYR_LIB_AMLOGIC_SCP_AML_SOC_H_
#define ZEPHYR_LIB_AMLOGIC_SCP_AML_SOC_H_

#include <stdbool.h>

/* Grant (on) or withdraw JTAG access, TF-A's select; 0 or -errno. */
int aml_jtag_set(bool on, unsigned int select);

#endif /* ZEPHYR_LIB_AMLOGIC_SCP_AML_SOC_H_ */
