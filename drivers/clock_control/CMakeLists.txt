# Copyright (c) 2026 BayLibre SAS
# SPDX-License-Identifier: Apache-2.0

zephyr_library_amend()
zephyr_library_sources_ifdef(CONFIG_CLOCK_CONTROL_AMLOGIC clock_control_amlogic.c)
zephyr_library_sources_ifdef(CONFIG_CLOCK_CONTROL_AMLOGIC_G12A clock_control_amlogic_g12a.c)
zephyr_library_sources_ifdef(CONFIG_CLOCK_CONTROL_AMLOGIC_GXL clock_control_amlogic_gxl.c)
