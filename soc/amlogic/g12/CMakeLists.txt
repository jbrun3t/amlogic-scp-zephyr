# Copyright (c) 2026 BayLibre SAS
# SPDX-License-Identifier: Apache-2.0

zephyr_include_directories(.)

# The image runs from the SCP SRAM: code and data share one RWX segment
zephyr_link_libraries($<TARGET_PROPERTY:linker,no_warn_rwx_segments>)

zephyr_sources(reset.c)
zephyr_sources_ifdef(CONFIG_SOC_G12B reset_g12b.c)
zephyr_sources_ifdef(CONFIG_SOC_SM1 reset_sm1.c)
zephyr_sources_ifdef(CONFIG_SOC_G12A reset_sm1.c)

set(SOC_LINKER_SCRIPT ${ZEPHYR_BASE}/include/zephyr/arch/arm/cortex_m/scripts/linker.ld CACHE INTERNAL "")
