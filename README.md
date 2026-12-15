# Amlogic SCP firmware for Zephyr

Zephyr module for the system control processor (Cortex-M3) for the following
Amlogic based boards:

| Board | SoC | Zephyr board |
|---|---|---|
| Libre Computer AML-S905X-CC, AML-S905X-CC-V2 | GXL (S905X) | `aml_s905x_cc/gxl/m3` |
| Libre Computer AML-S805X-AC | GXL (S805X) | `aml_s805x_ac/gxl/m3` |
| Khadas VIM | GXL (S905X) | `khadas_vim/gxl/m3` |
| Libre Computer AML-S905D3-CC | SM1 (S905D3) | `aml_s905d3_cc/sm1/m3` |
| Khadas VIM3L | SM1 (S905D3) | `khadas_vim3l/sm1/m3` |
| Libre Computer AML-A311D-CC | G12B (A311D) | `aml_a311d_cc/g12b/m3` |
| Khadas VIM3 | G12B (A311D) | `khadas_vim3/g12b/m3` |
| Radxa Zero | G12A (S905Y2) | `radxa_zero/g12a/m3` |
| Hardkernel ODROID-C2 | GXBB (S905) | `odroid_c2/gxbb/m3` |
| Amlogic S400 | AXG (A113D) | `s400/axg/m3` |

Built against Zephyr v4.5.0, with the `cmsis_6` module.

## Build

```sh
export ZEPHYR_BASE=<zephyr tree>
cmake -S app -B build -GNinja -DBOARD=aml_s905d3_cc/sm1/m3 \
	-DZEPHYR_MODULES=<cmsis_6 module> -DEXTRA_ZEPHYR_MODULES=$PWD
ninja -C build
```

G12A, G12B and SM1 load `build/zephyr/scp.img`, `zephyr.bin` in Amlogic's image header
(`scripts/scp_image.py`), which their builds write.

GX and AXG load the raw `zephyr.bin`, at most 40 KiB: their builds fail above that size.

On GXL and AXG it also starts the SCP, without BL301 (`AML_SCP_BL301=0`) while the SPL
does it on GXBB and G12/SM1

BL31 must be a TF-A that speaks Amlogic's secure SCPI.

