# Copyright (c) 2026 BayLibre SAS
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(amlogic_scp)

target_sources(app PRIVATE
	src/main.c
	src/scpi_legacy.c
	src/standby.c
	src/board_power.c
	src/suspend.c
	src/wake.c
)
target_sources_ifdef(CONFIG_APP_SCPI_NS app PRIVATE src/scpi_ns.c)
