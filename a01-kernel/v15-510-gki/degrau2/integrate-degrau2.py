#!/usr/bin/env python3
"""Integra degrau 2 no DTS da ACK. Idempotente-ish: aborta se marcador ja existe."""
import pathlib, sys
root = pathlib.Path.home()/"workspace/a01-kernel-510-gki/common-android13-5.10/arch/arm64/boot/dts/qcom"
msm = root/"msm8937.dtsi"; sdm = root/"sdm439.dtsi"; board = root/"samsung-a01q.dts"
t = msm.read_text()
if "degrau 2" in t and "ramoops" in t:
    sys.exit("ja integrado?")
def rep(old,new,cnt=1):
    global t
    assert t.count(old)>=cnt, old[:80]
    t=t.replace(old,new,cnt)

rep('#include <dt-bindings/interrupt-controller/irq.h>',
 '#include <dt-bindings/interrupt-controller/irq.h>\n#include <dt-bindings/iio/qcom,spmi-vadc.h>\n#include <dt-bindings/input/input.h>\n#include <dt-bindings/spmi/spmi.h>')

# pinctrl states apos uart sleep
anchor = """\t\t\tblsp1_uart2_sleep: blsp1-uart2-sleep {
\t\t\t\tpins = "gpio4", "gpio5";
\t\t\t\tfunction = "blsp_uart2";
\t\t\t\tdrive-strength = <2>;
\t\t\t\tbias-pull-down;
\t\t\t};
"""
states = anchor + """
\t\t\t/* degrau 2: sdc1/sdc2 (stock=mainline valor a valor) */
\t\t\tsdc1_default: sdc1-default-state {
\t\t\t\tclk-pins { pins = "sdc1_clk"; drive-strength = <16>; bias-disable; };
\t\t\t\tcmd-pins { pins = "sdc1_cmd"; drive-strength = <10>; bias-pull-up; };
\t\t\t\tdata-pins { pins = "sdc1_data"; drive-strength = <10>; bias-pull-up; };
\t\t\t\trclk-pins { pins = "sdc1_rclk"; bias-pull-down; };
\t\t\t};
\t\t\tsdc1_sleep: sdc1-sleep-state {
\t\t\t\tclk-pins { pins = "sdc1_clk"; drive-strength = <2>; bias-disable; };
\t\t\t\tcmd-pins { pins = "sdc1_cmd"; drive-strength = <2>; bias-pull-up; };
\t\t\t\tdata-pins { pins = "sdc1_data"; drive-strength = <2>; bias-pull-up; };
\t\t\t\trclk-pins { pins = "sdc1_rclk"; bias-pull-down; };
\t\t\t};
\t\t\tsdc2_default: sdc2-default-state {
\t\t\t\tclk-pins { pins = "sdc2_clk"; drive-strength = <16>; bias-disable; };
\t\t\t\tcmd-pins { pins = "sdc2_cmd"; drive-strength = <16>; bias-pull-up; };
\t\t\t\tdata-pins { pins = "sdc2_data"; drive-strength = <16>; bias-pull-up; };
\t\t\t};
\t\t\tsdc2_sleep: sdc2-sleep-state {
\t\t\t\tclk-pins { pins = "sdc2_clk"; drive-strength = <2>; bias-disable; };
\t\t\t\tcmd-pins { pins = "sdc2_cmd"; drive-strength = <2>; bias-pull-up; };
\t\t\t\tdata-pins { pins = "sdc2_data"; drive-strength = <2>; bias-pull-up; };
\t\t\t};
\t\t\tsdc2_cd_default: sdc2-cd-default-state {
\t\t\t\tpins = "gpio67"; function = "gpio";
\t\t\t\tdrive-strength = <2>; bias-pull-up;
\t\t\t};
\t\t\tgpio_key_default: gpio-key-default {
\t\t\t\tpins = "gpio91", "gpio127", "gpio128";
\t\t\t\tfunction = "gpio"; drive-strength = <2>; bias-pull-up;
\t\t\t};
"""
rep(anchor, states)

# regulators filhos
rep("""\t\t\t\tpm8953_regulators: regulators {
\t\t\t\t\tcompatible = "qcom,rpm-pm8953-regulators";
\t\t\t\t};""",
"""\t\t\t\tpm8953_regulators: regulators {
\t\t\t\t\tcompatible = "qcom,rpm-pm8953-regulators";
\t\t\t\t\t/* degrau 2: filhos minimos c/ consumidor (tensoes stock/DTBO) */
\t\t\t\t\tvdd_s3-supply = <&vph_pwr>;
\t\t\t\t\tvdd_s4-supply = <&vph_pwr>;
\t\t\t\t\tvdd_l4_l5_l6_l7_l16_l19-supply = <&pm8953_s4>;
\t\t\t\t\tvdd_l8_l11_l12_l13_l14_l15-supply = <&vph_pwr>;
\t\t\t\t\tvdd_l23-supply = <&pm8953_s3>;
\t\t\t\t\tpm8953_s3: s3 { regulator-min-microvolt = <856000>; regulator-max-microvolt = <1280000>; };
\t\t\t\t\tpm8953_s4: s4 { regulator-min-microvolt = <1900000>; regulator-max-microvolt = <2040000>; };
\t\t\t\t\tpm8953_l5: l5 { regulator-min-microvolt = <1800000>; regulator-max-microvolt = <1800000>; regulator-always-on; regulator-boot-on; };
\t\t\t\t\tpm8953_l7: l7 { regulator-min-microvolt = <1800000>; regulator-max-microvolt = <1800000>; };
\t\t\t\t\tpm8953_l8: l8 { regulator-min-microvolt = <2900000>; regulator-max-microvolt = <2900000>; };
\t\t\t\t\tpm8953_l11: l11 { regulator-min-microvolt = <2700000>; regulator-max-microvolt = <3300000>; };
\t\t\t\t\tpm8953_l12: l12 { regulator-min-microvolt = <1800000>; regulator-max-microvolt = <2950000>; };
\t\t\t\t\tpm8953_l13: l13 { regulator-min-microvolt = <3050000>; regulator-max-microvolt = <3100000>; };
\t\t\t\t\tpm8953_l23: l23 { regulator-min-microvolt = <800000>; regulator-max-microvolt = <1000000>; };
\t\t\t\t};""")

# SPMI filhos: inserir dentro de cada slave vazio
rep("""\t\t\tpm8953_0: pmic@0 {
\t\t\t\tcompatible = "qcom,pm8953",
\t\t\t\t\t     "qcom,spmi-pmic";
\t\t\t\treg = <0 0>;
\t\t\t\t#address-cells = <1>;
\t\t\t\t#size-cells = <0>;
\t\t\t\t/* power-on@800 (116/114), rtc@6000,
\t\t\t\t * vadc@3100, gpio@c000, mpp@a000... */
\t\t\t};""",
"""\t\t\tpm8953_0: pmic@0 {
\t\t\t\tcompatible = "qcom,pm8953", "qcom,spmi-pmic";
\t\t\t\treg = <0x0 SPMI_USID>;
\t\t\t\t#address-cells = <1>; #size-cells = <0>;
\t\t\t\tpm8953_pon: pon@800 {
\t\t\t\t\tcompatible = "qcom,pm8916-pon"; reg = <0x800>;
\t\t\t\t\tmode-bootloader = <0x2>; mode-recovery = <0x1>;
\t\t\t\t\tpwrkey { compatible = "qcom,pm8941-pwrkey";
\t\t\t\t\t\tinterrupts = <0x0 0x8 0 IRQ_TYPE_EDGE_BOTH>;
\t\t\t\t\t\tdebounce = <15625>; bias-pull-up; linux,code = <KEY_POWER>; };
\t\t\t\t\tpm8953_resin: resin { compatible = "qcom,pm8941-resin";
\t\t\t\t\t\tinterrupts = <0x0 0x8 1 IRQ_TYPE_EDGE_BOTH>;
\t\t\t\t\t\tdebounce = <15625>; bias-pull-up; linux,code = <KEY_VOLUMEDOWN>; };
\t\t\t\t};
\t\t\t\tpm8953_vadc: adc@3100 {
\t\t\t\t\tcompatible = "qcom,spmi-vadc"; reg = <0x3100>;
\t\t\t\t\tinterrupts = <0x0 0x31 0 IRQ_TYPE_EDGE_RISING>;
\t\t\t\t\t#address-cells = <1>; #size-cells = <0>; #io-channel-cells = <1>;
\t\t\t\t\tchannel@5 { reg = <VADC_VCOIN>; label = "vcoin"; };
\t\t\t\t\tchannel@7 { reg = <VADC_VSYS>; label = "vph_pwr"; };
\t\t\t\t\tchannel@8 { reg = <VADC_DIE_TEMP>; label = "die_temp"; };
\t\t\t\t\tchannel@9 { reg = <VADC_REF_625MV>; label = "ref_625mv"; };
\t\t\t\t\tchannel@a { reg = <VADC_REF_1250MV>; label = "ref_1250v"; };
\t\t\t\t\tchannel@32 { reg = <VADC_LR_MUX3_XO_THERM>; label = "xo_therm"; };
\t\t\t\t\tchannel@3c { reg = <VADC_LR_MUX3_BUF_XO_THERM>; label = "xo_therm_buf"; };
\t\t\t\t};
\t\t\t\tpm8953_temp: temp-alarm@2400 {
\t\t\t\t\tcompatible = "qcom,spmi-temp-alarm"; reg = <0x2400>;
\t\t\t\t\tinterrupts = <0x0 0x24 0 IRQ_TYPE_EDGE_RISING>;
\t\t\t\t\tio-channels = <&pm8953_vadc VADC_DIE_TEMP>; io-channel-names = "thermal";
\t\t\t\t\t#thermal-sensor-cells = <0>;
\t\t\t\t};
\t\t\t\tpm8953_rtc: rtc@6000 {
\t\t\t\t\tcompatible = "qcom,pm8941-rtc"; reg = <0x6000>, <0x6100>;
\t\t\t\t\treg-names = "rtc", "alarm";
\t\t\t\t\tinterrupts = <0x0 0x61 1 IRQ_TYPE_EDGE_RISING>;
\t\t\t\t};
\t\t\t\tpm8953_mpps: mpps@a000 {
\t\t\t\t\tcompatible = "qcom,spmi-mpp"; reg = <0xa000>;
\t\t\t\t\tgpio-controller; #gpio-cells = <2>;
\t\t\t\t\tinterrupts = <0x0 0xa0 0 IRQ_TYPE_NONE>, <0x0 0xa1 0 IRQ_TYPE_NONE>,
\t\t\t\t\t\t     <0x0 0xa2 0 IRQ_TYPE_NONE>, <0x0 0xa3 0 IRQ_TYPE_NONE>;
\t\t\t\t};
\t\t\t\tpm8953_gpios: gpio@c000 {
\t\t\t\t\tcompatible = "qcom,pm8953-gpio", "qcom,spmi-gpio"; reg = <0xc000>;
\t\t\t\t\tgpio-controller; gpio-ranges = <&pm8953_gpios 0 0 8>;
\t\t\t\t\t#gpio-cells = <2>; interrupt-controller; #interrupt-cells = <2>;
\t\t\t\t};
\t\t\t};""")

rep("""\t\t\tpmi632_2: pmic@2 {
\t\t\t\tcompatible = "qcom,pmi632",
\t\t\t\t\t     "qcom,spmi-pmic";
\t\t\t\treg = <2 0>;
\t\t\t\t#address-cells = <1>;
\t\t\t\t#size-cells = <0>;
\t\t\t\t/* smb5 chgr@1000..., qg qgauge@4800,
\t\t\t\t * vadc-hc@3100, gpio@c000, bcl, pbs... */
\t\t\t};""",
"""\t\t\tpmi632_2: pmic@2 {
\t\t\t\tcompatible = "qcom,pmi632", "qcom,spmi-pmic";
\t\t\t\treg = <0x2 SPMI_USID>;
\t\t\t\t#address-cells = <1>; #size-cells = <0>;
\t\t\t\t/* charger/qg/vbus FORA: degrau 4, teste supervisionado */
\t\t\t\tpmi632_adc: adc@3100 {
\t\t\t\t\tcompatible = "qcom,spmi-adc5"; reg = <0x3100>;
\t\t\t\t\tinterrupts = <0x2 0x31 0 IRQ_TYPE_EDGE_RISING>;
\t\t\t\t\t#address-cells = <1>; #size-cells = <0>; #io-channel-cells = <1>;
\t\t\t\t\tchannel@0 { reg = <ADC5_REF_GND>; qcom,pre-scaling = <1 1>; label = "ref_gnd"; };
\t\t\t\t\tchannel@1 { reg = <ADC5_1P25VREF>; qcom,pre-scaling = <1 1>; label = "ref_1250v"; };
\t\t\t\t\tchannel@6 { reg = <ADC5_DIE_TEMP>; qcom,pre-scaling = <1 1>; label = "die_temp"; };
\t\t\t\t\tchannel@7 { reg = <ADC5_USB_IN_I>; qcom,pre-scaling = <1 1>; label = "usb_in_i"; };
\t\t\t\t\tchannel@8 { reg = <ADC5_USB_IN_V_16>; qcom,pre-scaling = <1 16>; label = "usb_in_v"; };
\t\t\t\t\tchannel@9 { reg = <ADC5_CHG_TEMP>; qcom,pre-scaling = <1 1>; label = "chg_temp"; };
\t\t\t\t\tchannel@4b { reg = <ADC5_BAT_ID_100K_PU>; qcom,hw-settle-time = <200>; qcom,pre-scaling = <1 1>; qcom,ratiometric; label = "bat_id"; };
\t\t\t\t\tchannel@83 { reg = <ADC5_VPH_PWR>; qcom,pre-scaling = <1 3>; label = "vph_pwr"; };
\t\t\t\t\tchannel@84 { reg = <ADC5_VBAT_SNS>; qcom,pre-scaling = <1 3>; label = "vbat_sns"; };
\t\t\t\t};
\t\t\t\tpmi632_temp: temp-alarm@2400 {
\t\t\t\t\tcompatible = "qcom,spmi-temp-alarm"; reg = <0x2400>;
\t\t\t\t\tinterrupts = <0x2 0x24 0 IRQ_TYPE_EDGE_RISING>;
\t\t\t\t\tio-channels = <&pmi632_adc ADC5_DIE_TEMP>; io-channel-names = "thermal";
\t\t\t\t\t#thermal-sensor-cells = <0>;
\t\t\t\t};
\t\t\t\tpmi632_gpios: gpio@c000 {
\t\t\t\t\tcompatible = "qcom,pmi632-gpio", "qcom,spmi-gpio"; reg = <0xc000>;
\t\t\t\t\tgpio-controller; gpio-ranges = <&pmi632_gpios 0 0 8>;
\t\t\t\t\t#gpio-cells = <2>; interrupt-controller; #interrupt-cells = <2>;
\t\t\t\t};
\t\t\t\tpmi632_sdam: sdam@b600 {
\t\t\t\t\tcompatible = "qcom,spmi-sdam"; reg = <0xb600>;
\t\t\t\t\t#address-cells = <1>; #size-cells = <1>; ranges = <0 0xb600 0x100>;
\t\t\t\t};
\t\t\t};""")

# sdhc_1 regs/names/clocks
rep('reg-names = "hc_mem", "core_mem";\n\t\t\tinterrupts = <GIC_SPI 123',
    'reg-names = "hc", "core", "cqhci", "ice";\n\t\t\tinterrupts = <GIC_SPI 123')
rep("""\t\tsdhc_1: sdhci@7824900 {
\t\t\tcompatible = "qcom,sdhci-msm-v4";
\t\t\treg = <0x07824900 0x500>,
\t\t\t      <0x07824000 0x800>;""",
"""\t\tsdhc_1: sdhci@7824900 {
\t\t\tcompatible = "qcom,sdhci-msm-v4";
\t\t\treg = <0x07824900 0x500>, <0x07824000 0x800>,
\t\t\t      <0x07824e00 0x200>, <0x07803000 0x8000>;""")
rep("""\t\t\tclocks = <&gcc GCC_SDCC1_APPS_CLK>,
\t\t\t\t <&gcc GCC_SDCC1_AHB_CLK>,
\t\t\t\t <&xo_board>;
\t\t\tclock-names = "core", "iface", "xo";
\t\t\tbus-width = <8>;""",
"""\t\t\tclocks = <&gcc GCC_SDCC1_AHB_CLK>, <&gcc GCC_SDCC1_APPS_CLK>,
\t\t\t\t <&xo_board>, <&gcc GCC_SDCC1_ICE_CORE_CLK>;
\t\t\tclock-names = "iface", "core", "xo", "ice";
\t\t\tbus-width = <8>;""")
# sdhc_2 reg-names
t=t.replace('reg-names = "hc_mem", "core_mem";','reg-names = "hc", "core";',1)

# USB: substituir no inteiro (do usb: ate fim do soc antes timer)
start=t.index("\t\tusb: usb@78db000 {")
end=t.index("\n\t};\n\n\ttimer {")
usb_new = """\t\t/* degrau 2: femtoPHY 28nm @6c000 (nao ULPI 8916) */
\t\tusb_hs_phy: phy@6c000 {
\t\t\tcompatible = "qcom,usb-hs-28nm-femtophy";
\t\t\treg = <0x0006c000 0x200>;
\t\t\t#phy-cells = <0>;
\t\t\tclocks = <&rpmcc RPM_SMD_XO_CLK_SRC>,
\t\t\t\t <&gcc GCC_USB_HS_PHY_CFG_AHB_CLK>,
\t\t\t\t <&gcc GCC_USB2A_PHY_SLEEP_CLK>;
\t\t\tclock-names = "ref", "ahb", "sleep";
\t\t\tresets = <&gcc GCC_QUSB2_PHY_BCR>,
\t\t\t\t <&gcc GCC_USB2_HS_PHY_ONLY_BCR>;
\t\t\treset-names = "phy", "por";
\t\t\tstatus = "disabled";
\t\t};

\t\tusb: usb@78db000 {
\t\t\tcompatible = "qcom,ci-hdrc";
\t\t\treg = <0x078db000 0x200>, <0x078db200 0x200>;
\t\t\tinterrupts = <GIC_SPI 134 IRQ_TYPE_LEVEL_HIGH>,
\t\t\t\t     <GIC_SPI 140 IRQ_TYPE_LEVEL_HIGH>;
\t\t\tclocks = <&gcc GCC_USB_HS_AHB_CLK>,
\t\t\t\t <&gcc GCC_USB_HS_SYSTEM_CLK>;
\t\t\tclock-names = "iface", "core";
\t\t\tassigned-clocks = <&gcc GCC_USB_HS_SYSTEM_CLK>;
\t\t\tassigned-clock-rates = <133333333>;
\t\t\tresets = <&gcc GCC_USB_HS_BCR>;
\t\t\treset-names = "core";
\t\t\tphy_type = "ulpi";
\t\t\tdr_mode = "peripheral";
\t\t\thnp-disable; srp-disable; adp-disable;
\t\t\tphy-names = "usb-phy";
\t\t\tphys = <&usb_hs_phy>;
\t\t\t#reset-cells = <1>;
\t\t\tstatus = "disabled";
\t\t};"""
t=t[:start]+usb_new+t[end:]

# TSENS+qfprom dentro soc antes timer + thermal zones na raiz antes soc? zones apos soc fecha: inserir antes "\ttimer {"
tsens = """
\t\tqfprom: qfprom@a4000 {
\t\t\tcompatible = "qcom,sdm439-qfprom", "qcom,qfprom";
\t\t\treg = <0x000a4000 0x1000>;
\t\t\t#address-cells = <1>; #size-cells = <1>;
\t\t\ttsens_caldata: caldata@d0 { reg = <0x01d8 0x18>; };
\t\t};
\t\tts ens_placeholder: thermal-sensor@4a9000 { };
"""
# (placeholder removido abaixo)
tsens = """
\t\tqfprom: qfprom@a4000 {
\t\t\tcompatible = "qcom,sdm439-qfprom", "qcom,qfprom";
\t\t\treg = <0x000a4000 0x1000>;
\t\t\t#address-cells = <1>; #size-cells = <1>;
\t\t\ttsens_caldata: caldata@d0 { reg = <0x01d8 0x18>; };
\t\t};
\t\tts ens: thermal-sensor@4a9000 { };
""".replace("ts ens","tsens").replace("{ };","""{
\t\t\tcompatible = "qcom,sdm439-tsens", "qcom,msm8937-tsens";
\t\t\treg = <0x004a9000 0x1000>, <0x004a8000 0x1000>;
\t\t\tnvmem-cells = <&tsens_caldata>; nvmem-cell-names = "calib";
\t\t\t#qcom,sensors = <11>;
\t\t\tinterrupts = <GIC_SPI 184 IRQ_TYPE_LEVEL_HIGH>;
\t\t\tinterrupt-names = "uplow";
\t\t\t#thermal-sensor-cells = <1>;
\t\t};""")
rep("\n\t};\n\n\ttimer {", tsens+"\n\t};\n\n\ttimer {")

# thermal zones: inserir antes do fechamento final do arquivo? raiz: apos timer block
zones_names=["aoss","mdm-core","lpass","camera","cpuss1","cpu0","cpu1","cpu2","cpu3","cpuss0","gpu"]
zones="\n\tthermal-zones {\n"
for i,n in enumerate(zones_names):
    zones+=f'\t\t{n}-thermal {{ polling-delay-passive = <1000>; polling-delay = <1000>;\n\t\t\tthermal-sensors = <&tsens {i}>;\n\t\t\ttrips {{ trip-point0 {{ temperature = <85000>; hysteresis = <2000>; type = "hot"; }}; }}; }};\n'
zones+="\t};\n"
assert t.rstrip().endswith("};")
t=t.rstrip()[:-2]+zones+"};\n"
msm.write_text(t)

# sdm439: reserved ramoops/sec_debug/ss_plog
s=sdm.read_text()
assert "ramoops" not in s
s=s.replace("\t\tgpu_mem: gpu {", """\t\t/* degrau 2: cluster debug DTBO literal (ramoops stock) */
\t\tsec_debug_mem: sec-debug@9f000000 {
\t\t\tcompatible = "removed-dma-pool"; no-map;
\t\t\treg = <0x0 0x9f000000 0x0 0x900000>;
\t\t};
\t\tss_plog_mem: ss-plog@9f900000 {
\t\t\tcompatible = "ss_plog"; no-map;
\t\t\treg = <0x0 0x9f900000 0x0 0x200000>;
\t\t};
\t\tramoops_mem: ramoops@9fb00000 {
\t\t\tcompatible = "ramoops";
\t\t\treg = <0x0 0x9fb00000 0x0 0x100000>;
\t\t\trecord-size = <0x40000>; console-size = <0x40000>;
\t\t\tftrace-size = <0x40000>; pmsg-size = <0x40000>;
\t\t\tstatus = "okay";
\t\t};

\t\tgpu_mem: gpu {""",1)
sdm.write_text(s)

# board
b=board.read_text()
b=b.replace('qcom,msm-id = <353 0>;','qcom,msm-id = <353 0>;\n\tqcom,pmic-id = <0x10016 0x25 0 0>;')
b=b.replace("memory@80000000 {","memory {")
b=b.rstrip()[:-2]+"""
\tvph_pwr: vph-pwr-regulator {
\t\tcompatible = "regulator-fixed";
\t\tregulator-name = "vph_pwr";
\t\tregulator-min-microvolt = <3700000>;
\t\tregulator-max-microvolt = <3700000>;
\t\tregulator-always-on; regulator-boot-on;
\t};
\tgpio_keys: gpio-keys {
\t\tcompatible = "gpio-keys";
\t\tpinctrl-names = "default"; pinctrl-0 = <&gpio_key_default>;
\t\tvol_up {
\t\t\tlabel = "volume_up";
\t\t\tgpios = <&tlmm 91 GPIO_ACTIVE_LOW>;
\t\t\tlinux,input-type = <EV_KEY>; linux,code = <KEY_VOLUMEUP>;
\t\t\tdebounce-interval = <15>; linux,can-disable; gpio-key,wakeup;
\t\t};
\t};
};

/* degrau 2: ligar perifericos (sem supports-cqe, USB peripheral) */
&sdhc_1 {
\tvmmc-supply = <&pm8953_l8>; vqmmc-supply = <&pm8953_l5>;
\tpinctrl-names = "default", "sleep";
\tpinctrl-0 = <&sdc1_default>; pinctrl-1 = <&sdc1_sleep>;
\tcap-mmc-highspeed; mmc-ddr-1_8v; mmc-hs200-1_8v; mmc-hs400-1_8v;
\tstatus = "okay";
};
&sdhc_2 {
\tvmmc-supply = <&pm8953_l11>; vqmmc-supply = <&pm8953_l12>;
\tpinctrl-names = "default", "sleep";
\tpinctrl-0 = <&sdc2_default &sdc2_cd_default>;
\tpinctrl-1 = <&sdc2_sleep &sdc2_cd_default>;
\tcd-gpios = <&tlmm 67 GPIO_ACTIVE_HIGH>;
\tcap-sd-highspeed; sd-uhs-sdr104; sd-uhs-sdr50; sd-uhs-ddr50;
\tstatus = "okay";
};
&blsp1_uart2 { status = "okay"; };
&usb_hs_phy {
\tvdd-supply = <&pm8953_l23>;
\tvdda1p8-supply = <&pm8953_l7>;
\tvdda3p3-supply = <&pm8953_l13>;
\tstatus = "okay";
};
&usb { status = "okay"; };
"""
board.write_text(b)
print("ok")
