/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef ZEPHYR_INCLUDE_DT_BINDINGS_CLOCK_AMLOGIC_G12A_CLKC_H_
#define ZEPHYR_INCLUDE_DT_BINDINGS_CLOCK_AMLOGIC_G12A_CLKC_H_

/* SYS: A55 on SM1, A73 on G12B; SYS1: G12B A53; GP1: SM1 DSU */
#define AMLOGIC_G12A_CLKID_SYS_PLL	0
#define AMLOGIC_G12A_CLKID_SYS1_PLL	1
#define AMLOGIC_G12A_CLKID_GP0_PLL	2
#define AMLOGIC_G12A_CLKID_GP1_PLL	3
/* The source of clk81: turning it off runs clk81 from the crystal */
#define AMLOGIC_G12A_CLKID_FIXED_PLL	4
/*
 * CPU clocks: A53 on G12A and G12B, A55 on SM1 (CPU); G12B A73 (CPUB). Turning one off parks it on
 * the crystal, for the PLLs to stop; turning it on returns it to its setting before.
 */
#define AMLOGIC_G12A_CLKID_CPU		5
#define AMLOGIC_G12A_CLKID_CPUB		6

#endif /* ZEPHYR_INCLUDE_DT_BINDINGS_CLOCK_AMLOGIC_G12A_CLKC_H_ */
