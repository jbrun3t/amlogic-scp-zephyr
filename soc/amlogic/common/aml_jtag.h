/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * JTAG access the system control processor grants the application processors.
 */
#ifndef ZEPHYR_SOC_AMLOGIC_COMMON_AML_JTAG_H_
#define ZEPHYR_SOC_AMLOGIC_COMMON_AML_JTAG_H_

#include <stdbool.h>

/* Grant (on) or withdraw JTAG access, TF-A's select; 0 or -errno. */
int aml_jtag_set(bool on, unsigned int select);

#endif /* ZEPHYR_SOC_AMLOGIC_COMMON_AML_JTAG_H_ */
