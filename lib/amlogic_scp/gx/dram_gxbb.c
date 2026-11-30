/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * DRAM self-refresh is not offered on GXBB. Amlogic's GXBB BL30 does not stop at self-refresh: it
 * saves the PCTL and PUB state of both channels, powers the DDR PHY and PLL down (0x10001d4c) and
 * retrains the PUB at resume (0x1000127c); that sequence is not reproduced.
 */
#include <errno.h>

#include "aml_power.h"

int aml_dram_suspend(void)
{
	return -ENOTSUP;
}

int aml_dram_resume(void)
{
	return -ENOTSUP;
}
