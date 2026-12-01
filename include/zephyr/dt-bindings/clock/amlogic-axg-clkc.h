/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef ZEPHYR_INCLUDE_DT_BINDINGS_CLOCK_AMLOGIC_AXG_CLKC_H_
#define ZEPHYR_INCLUDE_DT_BINDINGS_CLOCK_AMLOGIC_AXG_CLKC_H_

/* A53 cluster clock (HHI_SYS_CPU_CLK_CNTL0 output) */
#define AMLOGIC_AXG_CLKID_CPU		0
#define AMLOGIC_AXG_CLKID_SYS_PLL	1
/* MPLL, the source of clk81: turning it off runs clk81 from the crystal */
#define AMLOGIC_AXG_CLKID_FIXED_PLL	2

#endif /* ZEPHYR_INCLUDE_DT_BINDINGS_CLOCK_AMLOGIC_AXG_CLKC_H_ */
