#!/usr/bin/env python3
"""Degrau 4: charging PMI632 (SMB5+QG, tetos duros FCC/ICL<=1A,
FV clamp 4.40V, setpoint pre-identidade 4.20V/500mA no DTS) +
WiFi wcn36xx/pronto-v3. Nada flashado; aparelho intocado."""
import pathlib, shutil, subprocess, sys
ROOT = pathlib.Path.home()/"workspace/a01-kernel-510-gki"
ACK = ROOT/"common-android13-5.10"
ST = ROOT/"degrau4/staging"
def read(p): return p.read_text()
def write(p,t): p.write_text(t)
def rep(p, old, new, cnt=1):
    t=read(p); assert old in t, (p, old[:100]); write(p, t.replace(old,new,cnt))
def append_before(p, anchor, text):
    rep(p, anchor, text+anchor)

marker = ACK/"drivers/power/supply/qcom_pmi632_charger.c"
if marker.exists(): sys.exit("ja integrado?")

# 1. patches das frentes MFD + VBUS
for patch in [ST/"01-mfd/0001-mfd-qcom-spmi-pmic-pm8953-pmi632.patch",
              ST/"08-vbus/0001-regulator-qcom_usb_vbus-add-pmi632.patch"]:
    r=subprocess.run(["git","apply",str(patch)],cwd=ACK,capture_output=True,text=True)
    print(patch.name, r.returncode, r.stderr[:300])
    assert r.returncode==0

# 2. drivers charger/QG com ajustes do coordenador
chg = read(ST/"04-smb5-driver/qcom_pmi632_charger.c")
chg = chg.replace("rascunho degrau 4 A01","degrau 4 A01")
chg = chg.replace("PMI632 SMB5 (rascunho):","PMI632 SMB5:")
# FV sem perfil: 4.20V conservador (frente 07), teto duro segue 4.40V
chg = chg.replace("#define PMI632_FV_MAX_UV\t4400000\t/* 4,40 V — teto, nao alvo */",
 "#define PMI632_FV_MAX_UV\t4400000\t/* 4,40 V — teto duro, nao alvo */\n#define PMI632_FV_DEFAULT_UV\t4200000\t/* pre-identidade (frente 07) */")
chg = chg.replace("chip->fv_uv = PMI632_FV_MAX_UV;","chip->fv_uv = PMI632_FV_DEFAULT_UV;")
write(marker, chg)

qg = read(ST/"06-qg/qcom_pmi632_qg.c")
qg = qg.replace("rascunho degrau 4","degrau 4")
# psy battery e do charger; QG expoe bms como downstream
qg = qg.replace('.name = "battery",','.name = "bms",')
# base via reg property (padrao filhos SPMI ACK), nao IORESOURCE_MEM
qg = qg.replace("""	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (!res)
		return -EINVAL;
	qg->base = res->start;""",
"""	rc = of_property_read_u32(dev->of_node, "reg", &qg->base);
	if (rc)
		return rc;""")
qg = qg.replace("\tstruct resource *res;\n","")
write(ACK/"drivers/power/supply/qcom_pmi632_qg.c", qg)

# 3. Kconfig/Makefile power supply
kc = ACK/"drivers/power/supply/Kconfig"
anchor = 'config CHARGER_QCOM_SMBB\n'
append_before(kc, anchor, '''config CHARGER_QCOM_PMI632_SMB5
\ttristate "Qualcomm PMI632 SMB5 charger (A01 degrau 4)"
\tdepends on MFD_SPMI_PMIC || COMPILE_TEST
\tdepends on OF
\tselect REGMAP_SPMI
\thelp
\t  SMB5 charger do PMI632 (SDM439/A01), BC1.2 micro-USB sem
\t  PD/HVDCP/QC. Tetos duros no driver: FCC/ICL <= 1,0 A,
\t  FV <= 4,40 V. Nao testado em aparelho.

config BATTERY_QCOM_PMI632_QG
\ttristate "Qualcomm PMI632 QGauge (A01 degrau 4)"
\tdepends on MFD_SPMI_PMIC || COMPILE_TEST
\tdepends on OF
\tdepends on IIO
\tdepends on NVMEM
\tselect REGMAP_SPMI
\thelp
\t  Fuel gauge QG do PMI632, somente leitura (psy "bms").
\t  SOC via OCV/monitored-battery ou SDAM; sem tabela OCV
\t  verificada, capacity degrada para -ENODATA.

''')
mk = ACK/"drivers/power/supply/Makefile"
rep(mk, "obj-$(CONFIG_CHARGER_QCOM_SMBB)\t+= qcom_smbb.o\n",
 "obj-$(CONFIG_CHARGER_QCOM_SMBB)\t+= qcom_smbb.o\n"
 "obj-$(CONFIG_CHARGER_QCOM_PMI632_SMB5)\t+= qcom_pmi632_charger.o\n"
 "obj-$(CONFIG_BATTERY_QCOM_PMI632_QG)\t+= qcom_pmi632_qg.o\n")

# 4. ADC5 canais faltantes (bat_therm 100k, bat_id 100k)
adc = ACK/"drivers/iio/adc/qcom-spmi-adc5.c"
rep(adc, """	[ADC5_AMUX_THM2]\t= ADC5_CHAN_TEMP("amux_thm2", 0,
					SCALE_HW_CALIB_PM5_SMB_TEMP)
};""",
"""	[ADC5_AMUX_THM2]\t= ADC5_CHAN_TEMP("amux_thm2", 0,
					SCALE_HW_CALIB_PM5_SMB_TEMP)
	/* degrau 4 PMI632: sem estas entradas o probe do adc5
	 * rejeita o canal bat_therm/bat_id declarado no DTS. */
	[ADC5_BAT_THERM_100K_PU] = ADC5_CHAN_TEMP("bat_therm", 0,
					SCALE_HW_CALIB_THERM_100K_PULLUP)
	[ADC5_BAT_ID_100K_PU]\t= ADC5_CHAN_VOLT("bat_id", 0,
					SCALE_HW_CALIB_DEFAULT)
};""")

# 5. pronto-v3 no qcom_wcnss.c: power-domains cx/mx + so vddpx
w = ACK/"drivers/remoteproc/qcom_wcnss.c"
rep(w, "#include <linux/platform_device.h>",
 "#include <linux/platform_device.h>\n#include <linux/pm_domain.h>\n#include <linux/pm_runtime.h>")
rep(w, """struct wcnss_data {
	size_t pmu_offset;
	size_t spare_offset;
""","""struct wcnss_data {
	size_t pmu_offset;
	size_t spare_offset;
	bool use_power_domains;
""")
rep(w, """	struct regulator_bulk_data *vregs;
	size_t num_vregs;
""","""	struct regulator_bulk_data *vregs;
	size_t num_vregs;
	struct device *pd_cx;
	struct device *pd_mx;
""")
append_before(w, "void qcom_wcnss_assign_iris",
"""/* degrau 4: pronto-v3 (SDM439) — cx/mx sao power-domains RPM,
 * unico regulator e vddpx 1,8V. Offsets pmu/spare iguais ao
 * pronto-v2 (forma mainline; nao verificado em aparelho). */
static const struct wcnss_data pronto_v3_data = {
	.pmu_offset = 0x1004,
	.spare_offset = 0x1088,
	.use_power_domains = true,
	.vregs = (struct wcnss_vreg_info[]) {
		{ "vddpx", 1800000, 1800000, 0 },
	},
	.num_vregs = 1,
};

""")
# start: liga power domains antes dos regulators
rep(w, """	ret = regulator_bulk_enable(wcnss->num_vregs, wcnss->vregs);
	if (ret)
		goto release_iris_lock;
""","""	if (wcnss->pd_cx) {
		ret = pm_runtime_get_sync(wcnss->pd_cx);
		if (ret < 0)
			goto release_iris_lock;
	}
	if (wcnss->pd_mx) {
		ret = pm_runtime_get_sync(wcnss->pd_mx);
		if (ret < 0) {
			pm_runtime_put_sync(wcnss->pd_cx);
			goto release_iris_lock;
		}
	}
	ret = regulator_bulk_enable(wcnss->num_vregs, wcnss->vregs);
	if (ret) {
		if (wcnss->pd_mx)
			pm_runtime_put_sync(wcnss->pd_mx);
		if (wcnss->pd_cx)
			pm_runtime_put_sync(wcnss->pd_cx);
		goto release_iris_lock;
	}
""")
# stop: desliga (best effort) apos pas_shutdown
rep(w, """	ret = qcom_scm_pas_shutdown(WCNSS_PAS_ID);
	if (ret)
		dev_err(wcnss->dev, "failed to shutdown: %d\\n", ret);

	return ret;
}""","""	ret = qcom_scm_pas_shutdown(WCNSS_PAS_ID);
	if (ret)
		dev_err(wcnss->dev, "failed to shutdown: %d\\n", ret);

	regulator_bulk_disable(wcnss->num_vregs, wcnss->vregs);
	if (wcnss->pd_mx)
		pm_runtime_put_sync(wcnss->pd_mx);
	if (wcnss->pd_cx)
		pm_runtime_put_sync(wcnss->pd_cx);

	return ret;
}""")
# probe: attach power domains
rep(w, """	ret = wcnss_init_regulators(wcnss, data->vregs, data->num_vregs);
	if (ret)
		goto free_rproc;
""","""	ret = wcnss_init_regulators(wcnss, data->vregs, data->num_vregs);
	if (ret)
		goto free_rproc;

	if (data->use_power_domains) {
		wcnss->pd_cx = dev_pm_domain_attach_by_name(&pdev->dev, "cx");
		if (IS_ERR(wcnss->pd_cx)) {
			ret = PTR_ERR(wcnss->pd_cx);
			goto free_rproc;
		}
		wcnss->pd_mx = dev_pm_domain_attach_by_name(&pdev->dev, "mx");
		if (IS_ERR(wcnss->pd_mx)) {
			ret = PTR_ERR(wcnss->pd_mx);
			goto free_rproc;
		}
	}
""")
rep(w, '{ .compatible = "qcom,pronto-v2-pil", &pronto_v2_data },',
 '{ .compatible = "qcom,pronto-v2-pil", &pronto_v2_data },\n\t{ .compatible = "qcom,pronto-v3-pil", &pronto_v3_data },')

# 6. DTS: pmi632.dtsi novo (extrai pmic@2/@3 do msm8937) + nos novos
msm = ACK/"arch/arm64/boot/dts/qcom/msm8937.dtsi"
t = read(msm)
start = t.index("\t\t\tpmi632_2: pmic@2 {")
end = t.index("\t\t};\n\n\t\t/* degrau 3: display")
block = t[start:end]
# dedent 3 tabs -> arquivo incluido dentro de spmi_bus (3 tabs base)
lines=[]
for ln in block.splitlines():
    lines.append(ln[3:] if ln.startswith("\t\t\t") else ln)
pmi = "\n".join(lines)+"\n"
# remove comentario charger fora, adiciona nos degrau4 dentro pmic@2 antes do fecho dele
pmi = pmi.replace("\t\t/* charger/qg/vbus FORA: degrau 4, teste supervisionado */\n","")
charger_qg = '''
		/* degrau 4: charger SMB5 + QGauge. Limites da placa
		 * (monitored-battery) pre-identidade: 500mA/4,20V;
		 * tetos duros no driver 1,0A/4,40V. IRQs stock. */
		pmi632_charger: charger@1000 {
			compatible = "qcom,pmi632-charger";
			reg = <0x1000>;
			monitored-battery = <&battery>;
			interrupts = <2 0x13 4 IRQ_TYPE_EDGE_BOTH>,
				     <2 0x16 1 IRQ_TYPE_EDGE_RISING>,
				     <2 0x13 6 IRQ_TYPE_EDGE_RISING>,
				     <2 0x10 1 IRQ_TYPE_EDGE_RISING>,
				     <2 0x13 3 IRQ_TYPE_EDGE_BOTH>,
				     <2 0x13 2 IRQ_TYPE_EDGE_RISING>,
				     <2 0x12 0 IRQ_TYPE_EDGE_RISING>;
			interrupt-names = "usbin-plugin", "wdog-bark",
					  "usbin-src-change", "chg-state-change",
					  "usbin-ov", "usbin-uv", "bat-temp";
		};
		pmi632_fuel_gauge: fuel-gauge@4800 {
			compatible = "qcom,pmi632-qg";
			reg = <0x4800>;
			monitored-battery = <&battery>;
			power-supplies = <&pmi632_charger>;
			io-channels = <&pmi632_adc ADC5_BAT_THERM_100K_PU>;
			io-channel-names = "bat-therm";
			interrupts = <2 0x48 0 IRQ_TYPE_EDGE_BOTH>,
				     <2 0x48 1 IRQ_TYPE_EDGE_BOTH>,
				     <2 0x48 2 IRQ_TYPE_EDGE_RISING>,
				     <2 0x48 3 IRQ_TYPE_EDGE_RISING>,
				     <2 0x48 4 IRQ_TYPE_EDGE_RISING>;
			interrupt-names = "batt-missing", "vbat-low",
					  "vbat-empty", "fifo-done",
					  "good-ocv";
		};
		/* VBUS/OTG: driver conhece compatible, no disabled
		 * (ilim nao programado; OTG fora do degrau 4). */
		pmi632_vbus: vbus@1100 {
			compatible = "qcom,pmi632-vbus-reg";
			reg = <0x1100>;
			status = "disabled";
		};
		pmi632_qg_sdam: sdam@b100 {
			compatible = "qcom,spmi-sdam";
			reg = <0xb100>;
			#address-cells = <1>; #size-cells = <1>;
			ranges = <0 0xb100 0x100>;
			status = "disabled";
		};
'''
# insere antes do fechamento do pmic@2 (primeiro "\t};\n" apos sdam@b600 block)
anchor = "\t\tpmi632_sdam: sdam@b600 {"
idx = pmi.index(anchor)
close = pmi.index("\n\t};\n", idx)
pmi = pmi[:close] + "\n" + charger_qg + pmi[close:]
# canal bat_therm no adc
pmi = pmi.replace('channel@83 { reg = <ADC5_VPH_PWR>;',
 'channel@4a { reg = <ADC5_BAT_THERM_100K_PU>; qcom,pre-scaling = <1 1>; qcom,ratiometric; label = "bat_therm"; };\n\t\t\tchannel@83 { reg = <ADC5_VPH_PWR>;')
header = """// SPDX-License-Identifier: GPL-2.0-only
/* PMI632 (SID 2/3) do SDM439/A01 — degrau 4. Incluido dentro do
 * spmi_bus do msm8937.dtsi. Charger/QG/VBUS: ver comentarios.
 * Nao testado em aparelho; flash proibido sem backup TWRP novo
 * fora do SD formatado, bateria >50%, carregador e ordem da Lizi. */
"""
# reindent +3 tabs
body = "\n".join(("\t\t\t"+ln if ln.strip() else ln) for ln in pmi.splitlines())+"\n"
write(ACK/"arch/arm64/boot/dts/qcom/pmi632.dtsi", header+body)
t = t[:start] + '\t\t\t#include "pmi632.dtsi"\n' + t[end:]
write(msm, t)

# Makefile DTS: pmi632.dtsi nao e dtb, nada a fazer (include textual)

# 7. placa: battery + wifi (trecho W2 com status okay)
board = ACK/"arch/arm64/boot/dts/qcom/samsung-a01q.dts"
bt = read(board)
assert "degrau 4" not in bt
wifi = read(ST/"w2-wifi-dts/trecho-dts.dtsi")
# tira cabecalho longo de staging e includes duplicados
wifi_body = wifi[wifi.index("&pm8953_regulators"):]
wifi_body = wifi_body.replace('status = "disabled";','status = "okay"; /* degrau4: pronto-v3 no driver; firmware do vendor */')
wifi_body = wifi_body.split("/*\n * Pra ligar")[0]
addition = """
/* degrau 4: bateria da placa, pre-identidade. Sem tabela OCV
 * (perfil Samsung nao confirmado; DTBO local e SM-A015F).
 * Setpoint conservador 500mA/4,20V; tetos duros no driver
 * FCC/ICL<=1,0A e FV<=4,40V. charge-term 100mA do stock. */
&{/} {
	battery: battery {
		compatible = "simple-battery";
		charge-full-design-microamp-hours = <3000000>;
		voltage-min-design-microvolt = <3400000>;
		voltage-max-design-microvolt = <4200000>;
		constant-charge-current-max-microamp = <500000>;
		constant-charge-voltage-max-microvolt = <4200000>;
		charge-term-current-microamp = <100000>;
	};
};

""" + wifi_body
write(board, bt.rstrip()+"\n"+addition)

# 8. bindings yaml
for f in ["qcom,pmi632-charger.yaml","qcom,pmi632-qg.yaml"]:
    shutil.copy(ST/"19-bindings"/f, ACK/"Documentation/devicetree/bindings/power/supply"/f)

print("integrado degrau4")
