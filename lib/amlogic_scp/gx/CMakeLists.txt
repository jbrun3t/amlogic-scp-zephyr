# Copyright (c) 2026 BayLibre SAS
# SPDX-License-Identifier: Apache-2.0

zephyr_library_sources(
  dram.c
  jtag.c
  soc_info.c
  topology.c
)
zephyr_library_sources_ifdef(CONFIG_SOC_GXL power_gxl.c)
