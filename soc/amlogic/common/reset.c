/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 */
#include <zephyr/device.h>
#include <zephyr/drivers/watchdog.h>

#include "aml_reset.h"

static const struct device *const wdt = DEVICE_DT_GET(DT_NODELABEL(wdt_ao));

void aml_soc_reset(void)
{
	const struct wdt_timeout_cfg reset = {
		.window.max = 1U,
		.flags = WDT_FLAG_RESET_SOC,
	};

	if (wdt_install_timeout(wdt, &reset) < 0 || wdt_setup(wdt, 0) != 0) {
		return;
	}
	for (;;) {
	}
}
