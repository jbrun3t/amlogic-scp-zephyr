# Amlogic SCP firmware for Zephyr

Zephyr module for the system control processor (Cortex-M3) of the Amlogic G12A, G12B, SM1, GXL,
GXBB and AXG SoCs: boards, SoC support (reset, SoC identification and thermal calibration for the
AP, JTAG access), drivers (UART, mailbox, GPIO, G12 AO pin control, eFuse, PWM, PWM regulator,
clocks, watchdog, AP power, DRAM controller) and the SCP firmware (`app/`), which serves the power
requests of TF-A's BL31 and, on GX and AXG, the CPU DVFS of Linux.

| Board | SoC | Zephyr board |
|---|---|---|
| Libre Computer AML-S905X-CC | GXL (S905X) | `aml_s905x_cc/gxl/m3` |
| Libre Computer AML-S805X-AC | GXL (S805X) | `aml_s805x_ac/gxl/m3` |
| Libre Computer AML-S905D3-CC | SM1 (S905D3) | `aml_s905d3_cc/sm1/m3` |
| Khadas VIM3L | SM1 (S905D3) | `khadas_vim3l/sm1/m3` |
| Libre Computer AML-A311D-CC | G12B (A311D) | `aml_a311d_cc/g12b/m3` |
| Khadas VIM3 | G12B (A311D) | `khadas_vim3/g12b/m3` |
| Radxa Zero | G12A (S905Y2) | `radxa_zero/g12a/m3` |
| Hardkernel ODROID-C2 | GXBB (S905) | `odroid_c2/gxbb/m3` |
| Amlogic S400 | AXG (A113D) | `s400/axg/m3` |

Built against Zephyr `da56cf412ec1e71197388a6b4e2279b4f3813a6e` (v4.5.0-4291-gda56cf412ec1), with
the `cmsis_6` module.

## Build

```sh
export ZEPHYR_BASE=<zephyr tree>
cmake -S app -B build -GNinja -DBOARD=aml_s905d3_cc/sm1/m3 \
	-DZEPHYR_MODULES=<cmsis_6 module> -DEXTRA_ZEPHYR_MODULES=$PWD
ninja -C build
```

G12A, G12B and SM1 load `build/zephyr/scp.img`, `zephyr.bin` in Amlogic's image header
(`scripts/scp_image.py`), which their builds write. GX and AXG load the raw `zephyr.bin`, at most
40 KiB: their builds fail above that size.

BL31 must be a TF-A that speaks Amlogic's secure SCPI. On GXL and AXG it also starts the SCP,
without BL301 (`AML_SCP_BL301=0`). Elsewhere the SPL starts it; on GXBB, from an image without
BL301.
