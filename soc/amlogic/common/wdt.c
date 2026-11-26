/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 */
#include <zephyr/kernel.h>
#include <zephyr/sys/sys_io.h>
#include <zephyr/sys/util.h>
#include <soc.h>

#include "aml_wdt.h"

/* AO_WATCHDOG_CNTL, then TCNT and RESET at +8 and +0xc (S905X datasheet, WATCHDOG_CNTL) */
#define WDT_TCNT		(AO_WATCHDOG_CNTL + 0x8)	/* ticks before the reset */
#define WDT_RESET		(AO_WATCHDOG_CNTL + 0xc)	/* any write restarts the count */

#define WDT_CNTL_TICK_EN	BIT(25)		/* tick generator on */
#define WDT_CNTL_CLK_EN		BIT(24)
#define WDT_CNTL_SYS_RESET_EN	BIT(21)		/* expiry resets the system */
#define WDT_CNTL_EN		BIT(18)		/* count the ticks */
#define WDT_CNTL_TICK_DIV	GENMASK(17, 0)	/* tick every TICK_DIV + 1 clocks */
#define WDT_TICK_1MS		(24000 - 1)	/* clock: the 24 MHz crystal (bit 19 clear) */

void aml_wdt_stop(void)
{
	sys_write32(sys_read32(AO_WATCHDOG_CNTL) & ~(WDT_CNTL_TICK_EN | WDT_CNTL_EN),
		    AO_WATCHDOG_CNTL);
}

void aml_wdt_reset(void)
{
	/* 1 ms ticks from the crystal, reset at the first: as Amlogic's BL30 writes it */
	sys_write32(WDT_CNTL_TICK_EN | WDT_CNTL_CLK_EN | WDT_CNTL_SYS_RESET_EN |
		    FIELD_PREP(WDT_CNTL_TICK_DIV, WDT_TICK_1MS), AO_WATCHDOG_CNTL);
	sys_write32(1, WDT_TCNT);
	sys_write32(0, WDT_RESET);
	sys_write32(sys_read32(AO_WATCHDOG_CNTL) | WDT_CNTL_EN, AO_WATCHDOG_CNTL);

	for (;;) {
	}
}
