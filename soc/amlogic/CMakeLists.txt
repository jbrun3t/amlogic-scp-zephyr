# Copyright (c) 2026 BayLibre SAS
# SPDX-License-Identifier: Apache-2.0

add_subdirectory(${CONFIG_SOC_SERIES})

zephyr_include_directories(common)
zephyr_sources(common/reset.c)
