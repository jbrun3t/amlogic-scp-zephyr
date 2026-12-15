.. zephyr:code-sample:: amlogic-scp
   :name: Amlogic SCP firmware

   Run system control firmware on the Cortex-M3 of Amlogic G12B, SM1 and GXL SoCs.

The system control processor handles CPU power, suspend, shutdown, and reboot
requests from Trusted Firmware-A through the Amlogic secure SCPI mailbox. On
GXL it also serves the CPU DVFS requests of Linux over legacy SCPI. The system
wakes from a virtual RTC alarm and, on the Khadas boards, the POWER key; from
power-off standby also from a serial console key.

Boards:

- Libre Computer AML-S905X-CC and AML-S905X-CC-V2 (GXL): ``aml_s905x_cc/gxl/m3``
- Libre Computer AML-S805X-AC (GXL): ``aml_s805x_ac/gxl/m3``
- Khadas VIM (GXL): ``khadas_vim/gxl/m3``
- Libre Computer AML-S905D3-CC (SM1): ``aml_s905d3_cc/sm1/m3``
- Khadas VIM3L (SM1): ``khadas_vim3l/sm1/m3``
- Libre Computer AML-A311D-CC (G12B): ``aml_a311d_cc/g12b/m3``
- Khadas VIM3 (G12B): ``khadas_vim3/g12b/m3``

The G12B and SM1 builds write ``zephyr/scp.img``, ``zephyr/zephyr.bin`` in
Amlogic's image header, which their boot chains load. GXL loads the raw
``zephyr/zephyr.bin``.
