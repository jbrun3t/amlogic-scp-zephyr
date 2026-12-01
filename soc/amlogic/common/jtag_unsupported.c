/*
 * Copyright (c) 2026 BayLibre SAS
 * SPDX-License-Identifier: Apache-2.0
 *
 * JTAG access is not offered on GX and AXG.
 */
#include <errno.h>
#include <zephyr/sys/util.h>

#include "aml_jtag.h"

int aml_jtag_set(bool on, unsigned int select)
{
	ARG_UNUSED(on);
	ARG_UNUSED(select);

	return -ENOTSUP;
}
