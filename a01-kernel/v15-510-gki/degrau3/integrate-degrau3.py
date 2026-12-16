#!/usr/bin/env python3
"""Degrau 3 display: DTS mdss/mdp/dsi/phy12nm (disabled, sem driver PHY/painel),
apps_iommu MDP, regulators L6/L10/L17, pinctrl painel/touch/i2c3, i2c3+touch
disabled, pwms/lcdb disabled, simple-framebuffer splash na placa.
Honesto: KMS nao proba sem PHY 12nm+panel driver+LCDB/PWM LPG (backports
futuros); simplefb e hipotese olive offset/formato nao provados no A01."""
import pathlib, sys
root = pathlib.Path.home()/"workspace/a01-kernel-510-gki/common-android13-5.10/arch/arm64/boot/dts/qcom"
msm = root/"msm8937.dtsi"; board = root/"samsung-a01q.dts"
t = msm.read_text()
if "degrau 3" in t:
    sys.exit("ja integrado?")
def rep(old,new):
    global t
    assert old in t, old[:90]
    t=t.replace(old,new,1)

rep('#include <dt-bindings/spmi/spmi.h>',
    '#include <dt-bindings/spmi/spmi.h>\n#include <dt-bindings/power/qcom-rpmpd.h>')

# regulators L6/L10/L17
rep("\t\t\t\t\tpm8953_l23: l23 { regulator-min-microvolt = <800000>; regulator-max-microvolt = <1000000>; };",
"""\t\t\t\t\tpm8953_l23: l23 { regulator-min-microvolt = <800000>; regulator-max-microvolt = <1000000>; };
\t\t\t\t\t/* degrau 3: display/touch (tensoes stock/DTBO) */
\t\t\t\t\tvdd_l9_l10_l17_l18_l22-supply = <&vph_pwr>;
\t\t\t\t\tpm8953_l6: l6 { regulator-min-microvolt = <1800000>; regulator-max-microvolt = <1800000>; };
\t\t\t\t\tpm8953_l10: l10 { regulator-min-microvolt = <2948000>; regulator-max-microvolt = <3300000>; };
\t\t\t\t\tpm8953_l17: l17 { regulator-min-microvolt = <2800000>; regulator-max-microvolt = <2900000>; };""")

# pinctrl states
anchor = """\t\t\tgpio_key_default: gpio-key-default {
\t\t\t\tpins = "gpio91", "gpio127", "gpio128";
\t\t\t\tfunction = "gpio"; drive-strength = <2>; bias-pull-up;
\t\t\t};
"""
rep(anchor, anchor + """
\t\t\t/* degrau 3: painel reset gpio60, TE gpio24, touch 64/65, i2c3 10/11 (DTBO) */
\t\t\tpanel_default: panel-default-state {
\t\t\t\tpins = "gpio60"; function = "gpio";
\t\t\t\tdrive-strength = <8>; bias-disable; output-high;
\t\t\t};
\t\t\tpanel_sleep: panel-sleep-state {
\t\t\t\tpins = "gpio60"; function = "gpio";
\t\t\t\tdrive-strength = <2>; bias-pull-down; input-enable;
\t\t\t};
\t\t\tmdss_te_default: mdss-te-default-state {
\t\t\t\tpins = "gpio24"; function = "mdp_vsync";
\t\t\t\tdrive-strength = <2>; bias-pull-down;
\t\t\t};
\t\t\ti2c3_default: i2c3-default-state {
\t\t\t\tpins = "gpio10", "gpio11"; function = "blsp_i2c3";
\t\t\t\tdrive-strength = <2>; bias-disable;
\t\t\t};
\t\t\ti2c3_sleep: i2c3-sleep-state {
\t\t\t\tpins = "gpio10", "gpio11"; function = "gpio";
\t\t\t\tdrive-strength = <2>; bias-disable;
\t\t\t};
\t\t\ttouch_default: touch-default-state {
\t\t\t\tint-pins { pins = "gpio65"; function = "gpio"; drive-strength = <8>; bias-disable; input-enable; };
\t\t\t\trst-pins { pins = "gpio64"; function = "gpio"; drive-strength = <8>; bias-pull-up; output-high; };
\t\t\t};
""")

# gcc parents DSI0
rep("""\t\t\tclocks = <&rpmcc RPM_SMD_XO_CLK_SRC>,
\t\t\t\t <&sleep_clk>;
\t\t\tclock-names = "xo", "sleep";""",
"""\t\t\tclocks = <&rpmcc RPM_SMD_XO_CLK_SRC>,
\t\t\t\t <&sleep_clk>,
\t\t\t\t <&mdss_dsi0_phy 1>, <&mdss_dsi0_phy 0>;
\t\t\tclock-names = "xo", "sleep", "dsi0pll", "dsi0pllbyte";""")

# pwms pm8953_1 + lcdb pmi632_3 (disabled, sem driver ACK)
rep("""\t\t\t\t/* analog-codec@f000,
\t\t\t\t * spm-regulator@2000, pwms@bc00... */
\t\t\t};""",
"""\t\t\t\t/* degrau 3: backlight PWM LPG, periodo stock 100us=10kHz
\t\t\t\t * (nao 100Hz), bank0, pm8953 gpio8. Sem driver na ACK. */
\t\t\t\tpm8953_pwm: pwms@bc00 {
\t\t\t\t\tcompatible = "qcom,pwm-lpg";
\t\t\t\t\treg = <0xbc00>;
\t\t\t\t\t#pwm-cells = <2>;
\t\t\t\t\tstatus = "disabled";
\t\t\t\t};
\t\t\t};""")
rep("""\t\t\t\t/* lcdb@ec00, vibrator@5700, lpg@b300,
\t\t\t\t * flash-led@d300, tri-led@d000... */
\t\t\t};""",
"""\t\t\t\t/* degrau 3: LCDB bias lab/ibb 4.6-6.0V faixa, setpoint
\t\t\t\t * desconhecido. Sem driver na ACK; nao inventar. */
\t\t\t\tpmi632_lcdb: lcdb@ec00 {
\t\t\t\t\tcompatible = "qcom,qpnp-lcdb-regulator";
\t\t\t\t\treg = <0xec00>;
\t\t\t\t\tstatus = "disabled";
\t\t\t\t};
\t\t\t};""")

# display + iommu + i2c3 nodes before sdhc_1 comment
anchor2 = "\t\t/*\n\t\t * SDHCI1 (eMMC)."
display = """\t\t/* degrau 3: display MDP5/DSI. PHY e 12nm (nao 28nm), sem
\t\t * driver na ACK nem mainline msm89x7; painel da unidade
\t\t * desconhecido (17 candidatos DTBO). Nos disabled: KMS
\t\t * nao proba ate backport PHY12nm+painel+LCDB+PWM LPG.
\t\t * fbcon degrau3 = simple-framebuffer splash na placa. */
\t\tapps_iommu: iommu@1e20000 {
\t\t\tcompatible = "qcom,msm8937-iommu", "qcom,msm-iommu-v1";
\t\t\tranges = <0 0x01e20000 0x20000>;
\t\t\tclocks = <&gcc GCC_SMMU_CFG_CLK>, <&gcc GCC_APSS_TCU_CLK>;
\t\t\tclock-names = "iface", "bus";
\t\t\tqcom,iommu-secure-id = <17>;
\t\t\t#address-cells = <1>; #iommu-cells = <1>; #size-cells = <1>;
\t\t\tiommu-ctx@15000 {
\t\t\t\tcompatible = "qcom,msm-iommu-v1-ns";
\t\t\t\treg = <0x15000 0x1000>;
\t\t\t\tinterrupts = <GIC_SPI 112 IRQ_TYPE_LEVEL_HIGH>;
\t\t\t};
\t\t};

\t\tmdss: display-subsystem@1a00000 {
\t\t\tcompatible = "qcom,mdss";
\t\t\treg = <0x01a00000 0x1000>, <0x01ab0000 0x3000>;
\t\t\treg-names = "mdss_phys", "vbif_phys";
\t\t\tranges;
\t\t\tpower-domains = <&gcc MDSS_GDSC>;
\t\t\tclocks = <&gcc GCC_MDSS_AHB_CLK>, <&gcc GCC_MDSS_AXI_CLK>,
\t\t\t\t <&gcc GCC_MDSS_VSYNC_CLK>;
\t\t\tclock-names = "iface", "bus", "vsync";
\t\t\tresets = <&gcc GCC_MDSS_BCR>;
\t\t\tinterrupts = <GIC_SPI 72 IRQ_TYPE_LEVEL_HIGH>;
\t\t\tinterrupt-controller; #interrupt-cells = <1>;
\t\t\t#address-cells = <1>; #size-cells = <1>;
\t\t\tstatus = "disabled";

\t\t\tmdp: display-controller@1a01000 {
\t\t\t\tcompatible = "qcom,msm8937-mdp5", "qcom,mdp5";
\t\t\t\treg = <0x01a01000 0x89000>; reg-names = "mdp_phys";
\t\t\t\tinterrupt-parent = <&mdss>; interrupts = <0>;
\t\t\t\tclocks = <&gcc GCC_MDSS_AHB_CLK>, <&gcc GCC_MDSS_AXI_CLK>,
\t\t\t\t\t <&gcc GCC_MDSS_MDP_CLK>, <&gcc GCC_MDSS_VSYNC_CLK>;
\t\t\t\tclock-names = "iface", "bus", "core", "vsync";
\t\t\t\tiommus = <&apps_iommu 0x15>;
\t\t\t\tports {
\t\t\t\t\t#address-cells = <1>; #size-cells = <0>;
\t\t\t\t\tport@0 { reg = <0>;
\t\t\t\t\t\tmdp5_intf1_out: endpoint {
\t\t\t\t\t\t\tremote-endpoint = <&mdss_dsi0_in>; }; };
\t\t\t\t};
\t\t\t};

\t\t\tmdss_dsi0: dsi@1a94000 {
\t\t\t\tcompatible = "qcom,mdss-dsi-ctrl";
\t\t\t\treg = <0x01a94000 0x300>; reg-names = "dsi_ctrl";
\t\t\t\tinterrupt-parent = <&mdss>; interrupts = <4>;
\t\t\t\tassigned-clocks = <&gcc BYTE0_CLK_SRC>, <&gcc PCLK0_CLK_SRC>;
\t\t\t\tassigned-clock-parents = <&mdss_dsi0_phy 0>,
\t\t\t\t\t\t\t <&mdss_dsi0_phy 1>;
\t\t\t\tclocks = <&gcc GCC_MDSS_MDP_CLK>, <&gcc GCC_MDSS_AHB_CLK>,
\t\t\t\t\t <&gcc GCC_MDSS_AXI_CLK>, <&gcc GCC_MDSS_BYTE0_CLK>,
\t\t\t\t\t <&gcc GCC_MDSS_PCLK0_CLK>, <&gcc GCC_MDSS_ESC0_CLK>;
\t\t\t\tclock-names = "mdp_core", "iface", "bus", "byte", "pixel", "core";
\t\t\t\tphys = <&mdss_dsi0_phy>;
\t\t\t\tpower-domains = <&rpmpd SDM439_VDDCX>;
\t\t\t\tvdda-supply = <&pm8953_l23>;
\t\t\t\tvddio-supply = <&pm8953_l6>;
\t\t\t\t#address-cells = <1>; #size-cells = <0>;
\t\t\t\tstatus = "disabled";
\t\t\t\tports {
\t\t\t\t\t#address-cells = <1>; #size-cells = <0>;
\t\t\t\t\tport@0 { reg = <0>;
\t\t\t\t\t\tmdss_dsi0_in: endpoint {
\t\t\t\t\t\t\tremote-endpoint = <&mdp5_intf1_out>; }; };
\t\t\t\t\tport@1 { reg = <1>;
\t\t\t\t\t\tmdss_dsi0_out: endpoint {
\t\t\t\t\t\t\tdata-lanes = <0 1 2>; }; };
\t\t\t\t};
\t\t\t};

\t\t\tmdss_dsi0_phy: phy@1a94400 {
\t\t\t\tcompatible = "qcom,dsi-phy-12nm";
\t\t\t\treg = <0x01a94400 0x300>, <0x01a94400 0x400>,
\t\t\t\t      <0x0193e000 0x30>;
\t\t\t\treg-names = "dsi_pll", "dsi_phy", "dsi_phy_regulator";
\t\t\t\t#clock-cells = <1>; #phy-cells = <0>;
\t\t\t\tclocks = <&gcc GCC_MDSS_AHB_CLK>, <&xo_board>;
\t\t\t\tclock-names = "iface", "ref";
\t\t\t\tvddio-supply = <&pm8953_l6>;
\t\t\t\tstatus = "disabled";
\t\t\t};
\t\t};

\t\t/* degrau 3: touch i2c3, controlador unidade desconhecido
\t\t * (FT5446@0x38 vs GT1151Q@0x14). Nos disabled, degrau 3.5. */
\t\ti2c_3: i2c@78b7000 {
\t\t\tcompatible = "qcom,i2c-qup-v2.2.1", "qcom,i2c-qup";
\t\t\treg = <0x078b7000 0x600>;
\t\t\tinterrupts = <GIC_SPI 97 IRQ_TYPE_LEVEL_HIGH>;
\t\t\tclocks = <&gcc GCC_BLSP1_AHB_CLK>,
\t\t\t\t <&gcc GCC_BLSP1_QUP3_I2C_APPS_CLK>;
\t\t\tclock-names = "iface", "core";
\t\t\tclock-frequency = <400000>;
\t\t\t#address-cells = <1>; #size-cells = <0>;
\t\t\tstatus = "disabled";
\t\t};

"""
rep(anchor2, display + anchor2)
msm.write_text(t)

b = board.read_text()
assert "degrau 3" not in b
b += """
/* degrau 3: simple-framebuffer splash (molde olive SDM439).
 * HIPOTESE nao provada no A01: offset +0x1000, 720x1520 r8g8b8.
 * Segura clocks MDSS+GDSC; KMS disabled sem PHY12nm/painel. */
/ {
\tchosen {
\t\tframebuffer@90001000 {
\t\t\tcompatible = "simple-framebuffer";
\t\t\treg = <0x0 0x90001000 0x0 0x478000>;
\t\t\twidth = <720>; height = <1520>;
\t\t\tstride = <2880>; format = "r8g8b8";
\t\t\tclocks = <&gcc GCC_MDSS_MDP_CLK>,
\t\t\t\t <&gcc GCC_MDSS_PCLK0_CLK>,
\t\t\t\t <&gcc GCC_MDSS_BYTE0_CLK>,
\t\t\t\t <&gcc GCC_MDSS_ESC0_CLK>,
\t\t\t\t <&gcc GCC_MDSS_AHB_CLK>,
\t\t\t\t <&gcc GCC_MDSS_AXI_CLK>,
\t\t\t\t <&gcc GCC_MDSS_VSYNC_CLK>;
\t\t\tclock-names = "mdp", "pixel", "byte", "esc",
\t\t\t\t      "iface", "bus", "vsync";
\t\t\tpower-domains = <&gcc MDSS_GDSC>;
\t\t};
\t};
\tbacklight: backlight {
\t\tcompatible = "pwm-backlight";
\t\tpwms = <&pm8953_pwm 0 100000>;
\t\tpower-supply = <&pm8953_l5>;
\t\tbrightness-levels = <0 16 32 64 96 128 160 192 224 255>;
\t\tdefault-brightness-level = <7>;
\t\tstatus = "disabled";
\t};
};
"""
board.write_text(b)
print("degrau3 DTS integrado")
