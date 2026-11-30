# Copyright (c) 2026 BayLibre SAS
# SPDX-License-Identifier: Apache-2.0

zephyr_library_sources(
  dram.c
  jtag.c
  soc_info.c
  topology.c
)
zephyr_library_sources_ifdef(CONFIG_SOC_G12A sm1.c power_g12a.c)
zephyr_library_sources_ifdef(CONFIG_SOC_G12B g12b.c power_g12b.c)
zephyr_library_sources_ifdef(CONFIG_SOC_SM1 sm1.c power_sm1.c)
