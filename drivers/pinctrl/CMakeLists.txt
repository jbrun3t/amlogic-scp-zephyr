# Copyright (c) 2026 BayLibre SAS
# SPDX-License-Identifier: Apache-2.0

zephyr_library_amend()
zephyr_library_sources_ifdef(CONFIG_PINCTRL_AMLOGIC_G12A_AO pinctrl_amlogic_g12a_ao.c)
