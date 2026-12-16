#!/usr/bin/env python3
"""Degrau 3.5: DSI PHY/PLL 12nm + LCDB PMI632 + PWM LPG PM8953 +
painel data-driven (17 candidatos). Nos KMS/painel/LCDB seguem
disabled: painel da unidade e setpoint LCDB desconhecidos ate
identidade no 4.9. simplefb continua. Nada flashado."""
import pathlib, shutil, subprocess, sys
ROOT=pathlib.Path.home()/"workspace/a01-kernel-510-gki"
ACK=ROOT/"common-android13-5.10"; ST=ROOT/"degrau3.5/staging"
def read(p): return p.read_text()
def write(p,t): p.write_text(t)
def rep(p,old,new):
    t=read(p); assert old in t,(p,old[:80]); write(p,t.replace(old,new,1))
if (ACK/"drivers/gpu/drm/msm/dsi/phy/dsi_phy_12nm.c").exists(): sys.exit("ja integrado")
# patch phy (diff -ruN a/ b/, strip 1)
r=subprocess.run(["patch","-p1","--forward","-i",str(ST/"13-phy-driver/0001-dsi-phy-12nm-integracao.patch")],cwd=ACK,capture_output=True,text=True)
print(r.stdout[-500:],r.stderr[-500:]); assert r.returncode==0
shutil.copy(ST/"13-phy-driver/dsi_phy_12nm.c",ACK/"drivers/gpu/drm/msm/dsi/phy/dsi_phy_12nm.c")
pll=read(ST/"02-dsi-pll/dsi_pll_12nm.c.rascunho")
pll=pll.replace("RASCUNHO degrau 3.5 — NÃO COMPILADO, NÃO TESTADO EM APARELHO.","Degrau 3.5 — compilado na VM, NÃO TESTADO EM APARELHO.")
write(ACK/"drivers/gpu/drm/msm/dsi/pll/dsi_pll_12nm.c",pll)
shutil.copy(ST/"14-lcdb-driver/qpnp-lcdb-regulator.c",ACK/"drivers/regulator/qpnp-lcdb-regulator.c")
shutil.copy(ST/"15-pwm-driver/pwm-qcom-lpg.c",ACK/"drivers/pwm/pwm-qcom-lpg.c")
shutil.copy(ST/"16-panel-driver/panel-samsung-a01q.c",ACK/"drivers/gpu/drm/panel/panel-samsung-a01q.c")
# Kconfig/Makefile LCDB
kc=ACK/"drivers/regulator/Kconfig"
t=read(kc); anchor="config REGULATOR_QCOM_LABIBB\n"
assert anchor in t
# insere depois do bloco labibb: acha proximo config apos anchor
i=t.index(anchor); j=t.find("\nconfig ",i+10)
block='''
config REGULATOR_QPNP_LCDB
\ttristate "Qualcomm QPNP LCDB support (PMI632, A01 degrau 3.5)"
\tdepends on SPMI
\thelp
\t  LCDB lab/ibb do PMI632, perfil fixo, setpoint por read-back
\t  (sem tensao inventada). No DT disabled ate identidade.

'''
write(kc,t[:j+1]+block+t[j+1:])
rep(ACK/"drivers/regulator/Makefile","obj-$(CONFIG_REGULATOR_QCOM_LABIBB) += qcom-labibb-regulator.o\n",
"obj-$(CONFIG_REGULATOR_QCOM_LABIBB) += qcom-labibb-regulator.o\nobj-$(CONFIG_REGULATOR_QPNP_LCDB) += qpnp-lcdb-regulator.o\n")
# PWM
kc=ACK/"drivers/pwm/Kconfig"; t=read(kc)
write(kc,t.rstrip()+"\n\nconfig PWM_QTI_LPG\n\ttristate \"Qualcomm LPG PWM support (PM8953, A01 degrau 3.5)\"\n\tdepends on SPMI\n\thelp\n\t  PWM LPG sem SDAM/LUT, backlight PM8953 pwms@bc00 canal 0.\n")
mk=ACK/"drivers/pwm/Makefile"; t=read(mk)
write(mk,t.rstrip()+"\nobj-$(CONFIG_PWM_QTI_LPG)\t+= pwm-qcom-lpg.o\n")
# Panel
kc=ACK/"drivers/gpu/drm/panel/Kconfig"; t=read(kc)
write(kc,t.rstrip()+"\n\nconfig DRM_PANEL_SAMSUNG_A01Q\n\ttristate \"Samsung Galaxy A01 panel (data-driven, 17 candidatos)\"\n\tdepends on OF\n\tdepends on DRM_MIPI_DSI\n\tdepends on BACKLIGHT_CLASS_DEVICE\n\thelp\n\t  Painel DSI 720x1520 do A01; compatible escolhe a desc.\n\t  No DTS disabled ate identidade da unidade no 4.9.\n")
mk=ACK/"drivers/gpu/drm/panel/Makefile"; t=read(mk)
write(mk,t.rstrip()+"\nobj-$(CONFIG_DRM_PANEL_SAMSUNG_A01Q) += panel-samsung-a01q.o\n")
# DTS: pwm reg com tamanho (driver exige), continua disabled
msm=ACK/"arch/arm64/boot/dts/qcom/msm8937.dtsi"
rep(msm,'compatible = "qcom,pwm-lpg";\n\t\t\t\t\treg = <0xbc00>;','compatible = "qcom,pwm-lpg";\n\t\t\t\t\treg = <0xbc00 0x100>;')
rep(msm,"/* degrau 3: display MDP5/DSI. PHY e 12nm (nao 28nm), sem\n\t\t * driver na ACK nem mainline msm89x7; painel da unidade\n\t\t * desconhecido (17 candidatos DTBO). Nos disabled: KMS\n\t\t * nao proba ate backport PHY12nm+painel+LCDB+PWM LPG.",
"/* degrau 3.5: drivers PHY/PLL 12nm+painel+LCDB+PWM LPG\n\t\t * integrados e compilando, mas painel da unidade e\n\t\t * setpoint LCDB desconhecidos (17 candidatos DTBO,\n\t\t * identidade no 4.9 pendente). Nos disabled de\n\t\t * proposito: KMS nao proba com compatible chutado.")
# LCDB node detalhado disabled
pmi=ACK/"arch/arm64/boot/dts/qcom/pmi632.dtsi"; t=read(pmi)
import re
m=re.search(r"\t\t\tpmi632_lcdb: lcdb@ec00 \{.*?\n\t\t\t\};\n",t,re.S)
assert m, "lcdb node"
new='''\t\t\tpmi632_lcdb: lcdb@ec00 {
\t\t\t\tcompatible = "qcom,qpnp-lcdb-regulator";
\t\t\t\t#address-cells = <1>;
\t\t\t\t#size-cells = <1>;
\t\t\t\treg = <0xec00 0x100>;
\t\t\t\tinterrupts = <0x3 0xec 0x1 IRQ_TYPE_EDGE_RISING>;
\t\t\t\tinterrupt-names = "sc-irq";
\t\t\t\tqcom,voltage-step-ramp;
\t\t\t\t/* degrau 3.5: driver integrado, no disabled.
\t\t\t\t * Setpoint lab/ibb desconhecido (read-back
\t\t\t\t * 0xec71/0xec81, sem tensao no DT). So ligar
\t\t\t\t * apos identidade no 4.9 + painel confirmado. */
\t\t\t\tstatus = "disabled";
\t\t\t\tlcdb_ldo_vreg: ldo {
\t\t\t\t\tlabel = "ldo";
\t\t\t\t\tregulator-name = "lcdb_ldo";
\t\t\t\t\tregulator-min-microvolt = <4000000>;
\t\t\t\t\tregulator-max-microvolt = <6000000>;
\t\t\t\t};
\t\t\t\tlcdb_ncp_vreg: ncp {
\t\t\t\t\tlabel = "ncp";
\t\t\t\t\tregulator-name = "lcdb_ncp";
\t\t\t\t\tregulator-min-microvolt = <4000000>;
\t\t\t\t\tregulator-max-microvolt = <6000000>;
\t\t\t\t};
\t\t\t\tlcdb_bst_vreg: bst {
\t\t\t\t\tlabel = "bst";
\t\t\t\t\tregulator-name = "lcdb_bst";
\t\t\t\t\tregulator-min-microvolt = <4700000>;
\t\t\t\t\tregulator-max-microvolt = <6275000>;
\t\t\t\t};
\t\t\t};
'''
write(pmi,t[:m.start()]+new+t[m.end():])
# painel disabled na placa, compatible que nao casa
board=ACK/"arch/arm64/boot/dts/qcom/samsung-a01q.dts"; bt=read(board)
assert "PAINEL-NAO-IDENTIFICADO" not in bt
bt=bt.rstrip()+'''

/* degrau 3.5: painel data-driven integrado (17 desc), no disabled
 * com compatible que nao casa de proposito. Identidade da unidade
 * no 4.9 escolhe o compatible; nunca chutar (bias lab/ibb errado
 * e risco fisico). Lista em degrau3.5/staging/16-panel-driver. */
&mdss_dsi0 {
\tpanel@0 {
\t\tcompatible = "samsung,a01q-PAINEL-NAO-IDENTIFICADO-panel";
\t\treg = <0>;
\t\tstatus = "disabled";
\t\treset-gpios = <&tlmm 60 GPIO_ACTIVE_LOW>;
\t\tbklight_en-supply = <&pm8953_l5>;
\t\tvddio-supply = <&pm8953_l6>;
\t\tlab-supply = <&lcdb_ldo_vreg>;
\t\tibb-supply = <&lcdb_ncp_vreg>;
\t\tbacklight = <&backlight>;
\t\tport {
\t\t\tpanel_in: endpoint {
\t\t\t\tdata-lanes = <0 1 2>;
\t\t\t\tremote-endpoint = <&mdss_dsi0_out>;
\t\t\t};
\t\t};
\t};
};
'''
write(board,bt)
print("integrado degrau3.5")
