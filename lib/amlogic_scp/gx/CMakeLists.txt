# Copyright (c) 2026 BayLibre SAS
# SPDX-License-Identifier: Apache-2.0

zephyr_library_sources_ifdef(CONFIG_SOC_GXBB dram_gxbb.c)
zephyr_library_sources_ifdef(CONFIG_SOC_GXL dram_gxl.c)
zephyr_library_sources(jtag.c)
zephyr_library_sources_ifdef(CONFIG_SOC_GXBB soc_info_gxbb.c)
zephyr_library_sources_ifdef(CONFIG_SOC_GXL soc_info_gxl.c)
zephyr_library_sources(power_gx.c topology.c)
zephyr_library_sources_ifdef(CONFIG_SOC_GXBB power_gxbb.c)
zephyr_library_sources_ifdef(CONFIG_SOC_GXL power_gxl.c)
