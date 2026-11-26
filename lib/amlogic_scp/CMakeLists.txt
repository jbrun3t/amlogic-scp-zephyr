# Copyright (c) 2026 BayLibre SAS
# SPDX-License-Identifier: Apache-2.0

zephyr_library_named(amlogic_scp)
zephyr_include_directories(.)

add_subdirectory(${CONFIG_SOC_SERIES})
