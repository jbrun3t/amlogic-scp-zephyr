/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * AO watchdog, the same block on GX and G12. Its reset leaves the AO domain, so the SCP and the AO
 * pads, as they are.
 */
#ifndef ZEPHYR_SOC_AMLOGIC_COMMON_AML_WDT_H_
#define ZEPHYR_SOC_AMLOGIC_COMMON_AML_WDT_H_

#include <zephyr/toolchain.h>

/* Stop the watchdog a boot stage may have left running. */
void aml_wdt_stop(void);
/* Reset the SoC through the watchdog, 1 ms from now. */
FUNC_NORETURN void aml_wdt_reset(void);

#endif /* ZEPHYR_SOC_AMLOGIC_COMMON_AML_WDT_H_ */
