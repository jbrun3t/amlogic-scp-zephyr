# Copyright (c) 2026 BayLibre SAS
# SPDX-License-Identifier: Apache-2.0

zephyr_library_amend()
zephyr_library_sources_ifdef(CONFIG_GPIO_AMLOGIC gpio_amlogic.c)
zephyr_library_sources_ifdef(CONFIG_GPIO_AMLOGIC_GX gpio_amlogic_gx.c)
