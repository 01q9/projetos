// SPDX-License-Identifier: GPL-2.0-only
/*
 * qcom_pmi632_charger.c — esqueleto enxuto do charger SMB5 do PMI632
 * para o kernel 5.10 (ACK android13-5.10) do Galaxy A01 (SM-A015M).
 *
 * Origem: degrau 4. Degrau 7 (auditoria pre-build): politica
 * fail-safe de enable — charging desligado no inicio do probe e em
 * todo erro, so religado no fim com limites aplicados e gates de
 * presenca/OV/termico (flags de HW, sem limiar inventado) limpos;
 * bite do watchdog desabilita charging; suspend/shutdown/remove
 * desligam, resume reclassifica e religa. NAO testado em hardware,
 * NAO flashar sem perfil stock + teste vigiado com medidor.
 *
 * Escopo deliberadamente minimo e conservador:
 *  - micro-USB / BC1.2 (APSD) apenas; sem USB-PD, sem HVDCP/QC/AFC.
 *    O PMI632 nao suporta PD (downstream: pd_not_supported = true) e
 *    o downstream do SDM439 desliga HVDCP (HVDCP_EN_BIT = 0).
 *  - Tetos duros no codigo, acima de qualquer DT/userspace:
 *      FCC <= 1,0 A, ICL <= 1,0 A, FV <= 4,40 V.
 *    Sao os limites do aparelho (5 W / 5 V / 1 A), NAO os tetos do
 *    silicio PMI632 (FCC/ICL 3 A, FV 4,8 V no downstream).
 *  - power_supply "usb" + "battery" minimos. SOC/Vbat/Ibat/temp sao
 *    do fuel-gauge QGauge (frente propria); aqui retornam -ENODATA
 *    em vez de valor inventado. Quando o qcom_qg entrar, o psy
 *    "battery" deve migrar para ele e este driver fica com "usb".
 *
 * Modelo de barramento (conferido na ACK 5.10 local): o pai MFD
 * (drivers/mfd/qcom-spmi-pmic.c, spmi_driver) cria o regmap com
 * devm_regmap_init_spmi_ext() e popula os filhos via
 * devm_of_platform_populate(). Os filhos (qcom-spmi-temp-alarm,
 * qcom-spmi-adc5, qcom_usb_vbus-regulator, qcom-pmic-typec) sao
 * platform_driver e pegam o regmap do pai com
 * dev_get_regmap(dev->parent, NULL), lendo a base de "reg".
 * Este driver segue exatamente esse padrao — nao e spmi_driver.
 *
 * Registradores: SOMENTE os confirmados no downstream 4.9 do A01
 * (drivers/power/supply/qcom/smb5-reg.h + smb5-lib.c + qpnp-smb5.c).
 * O que nao foi confirmado esta marcado TODO e nao e escrito.
 * Enderecos abaixo sao offsets de periferico relativos a base do
 * CHGR (reg = <0x1000> no DT proposto); com essa base batem 1:1
 * com os enderecos absolutos do downstream.
 *
 * Copyright (c) 2026 — rascunho do projeto A01 kernel 5.10.
 */

#include <linux/delay.h>
#include <linux/device.h>
#include <linux/interrupt.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/power_supply.h>
#include <linux/regmap.h>
#include <linux/regulator/consumer.h>
#include <linux/workqueue.h>

/* ------------------------------------------------------------------ */
/* Limites inegociaveis do A01 (clamp acima de DT e de userspace)     */
/* ------------------------------------------------------------------ */
#define PMI632_FCC_MAX_UA	1000000	/* 1,0 A */
#define PMI632_ICL_MAX_UA	1000000	/* 1,0 A */
#define PMI632_FV_MAX_UV	4400000	/* 4,40 V — teto duro, nao alvo */
#define PMI632_FV_DEFAULT_UV	4200000	/* pre-identidade (frente 07) */
/*
 * Defaults sem perfil de bateria no DT (monitored-battery):
 * FCC conservador de 500 mA e FV conservador de 4,20 V.
 * TODO(degrau4): substituir pelo perfil Samsung do DTBO stock
 * (FV/FCC reais da celula de 3000 mAh). Se o FV stock for menor
 * que 4,40 V, o default abaixo esta ERRADO para uso continuo —
 * ele so existe para o bring-up vigiado nao herdar um FV maior
 * ainda do bootloader. Nao subir sem confirmar o perfil.
 */
#define PMI632_FCC_DEFAULT_UA	500000
#define PMI632_ICL_SDP_UA	500000	/* SDP/float/desconhecido */
#define PMI632_ICL_DCP_UA	1000000	/* DCP/CDP, ja no teto */

/* ------------------------------------------------------------------ */
/* Perifericos SMB5 (downstream smb5-reg.h: CHGR 0x1000, DCDC 0x1100, */
/* BATIF 0x1200, USBIN 0x1300, TYPEC 0x1500, MISC 0x1600)             */
/* ------------------------------------------------------------------ */
#define CHGR_OFF	0x000
#define DCDC_OFF	0x100
#define BATIF_OFF	0x200
#define USBIN_OFF	0x300
#define TYPEC_OFF	0x500
#define MISC_OFF	0x600

#define PERPH_TYPE_OFF		0x04
#define PERPH_SUBTYPE_OFF	0x05
#define INT_RT_STS_OFF		0x10

/* CHGR */
#define BATTERY_CHARGER_STATUS_1	(CHGR_OFF + 0x06)
#define BATTERY_CHARGER_STATUS_MASK	GENMASK(2, 0)
enum pmi632_chg_state {
	CHG_INHIBIT = 0,
	CHG_TRICKLE,
	CHG_PRE,
	CHG_FULLON,
	CHG_TAPER,
	CHG_TERMINATE,
	CHG_PAUSE,
	CHG_DISABLE,
};
#define BATTERY_CHARGER_STATUS_2	(CHGR_OFF + 0x07)
#define CHARGER_ERROR_BAT_OV_BIT	BIT(1)
#define BATTERY_CHARGER_STATUS_5	(CHGR_OFF + 0x0b)
#define BATTERY_CHARGER_STATUS_7	(CHGR_OFF + 0x0d)
/* smb5-reg.h downstream: flags termicas de HW (JEITA), sem limiar nosso */
#define BAT_TEMP_HOT_SOFT_BIT		BIT(5)
#define BAT_TEMP_COLD_SOFT_BIT		BIT(4)
#define BAT_TEMP_TOO_HOT_BIT		BIT(3)
#define BAT_TEMP_TOO_COLD_BIT		BIT(2)
#define BAT_TEMP_TOO_HOT_AFP_BIT	BIT(1)
#define BAT_TEMP_TOO_COLD_AFP_BIT	BIT(0)
#define BAT_TEMP_GATE_MASK		(BAT_TEMP_HOT_SOFT_BIT | \
					 BAT_TEMP_COLD_SOFT_BIT | \
					 BAT_TEMP_TOO_HOT_BIT | \
					 BAT_TEMP_TOO_COLD_BIT | \
					 BAT_TEMP_TOO_HOT_AFP_BIT | \
					 BAT_TEMP_TOO_COLD_AFP_BIT)
#define ENABLE_TRICKLE_BIT		BIT(2)
#define ENABLE_PRE_CHARGING_BIT		BIT(1)
#define ENABLE_FULLON_MODE_BIT		BIT(0)
#define CHARGING_ENABLE_CMD		(CHGR_OFF + 0x42)
#define CHARGING_ENABLE_CMD_BIT		BIT(0)
#define CHGR_FAST_CHARGE_CURRENT_CFG	(CHGR_OFF + 0x61)
#define CHGR_FLOAT_VOLTAGE_CFG		(CHGR_OFF + 0x70)
/*
 * Encodings do PMI632 (downstream qpnp-smb5.c, smb5_pmi632_params):
 *   FCC: min 0,       max silicio 3 A,   passo 50 mA
 *   FV:  min 3,6 V,   max silicio 4,8 V, passo 10 mV
 *   ICL: min 0,       max silicio 3 A,   passo 50 mA
 * A escrita e val_raw = (val - min) / passo (smblib_set_charge_param).
 * Usamos divisao inteira (piso): arredonda sempre para baixo, ou
 * seja, para o lado seguro em corrente e em tensao.
 */
#define FCC_MIN_UA	0
#define FCC_STEP_UA	50000
#define FV_MIN_UV	3600000
#define FV_STEP_UV	10000
#define ICL_MIN_UA	0
#define ICL_STEP_UA	50000

/* DCDC */
#define ICL_STATUS			(DCDC_OFF + 0x07)
#define POWER_PATH_STATUS		(DCDC_OFF + 0x0b)
#define USE_USBIN_BIT			BIT(4)
#define VALID_INPUT_POWER_SOURCE_BIT	BIT(0)
/*
 * DCDC_CMD_OTG (+0x40) e DCDC_OTG_CFG (+0x53) sao do regulador
 * VBUS/OTG (frente 08, qcom_usb_vbus-regulator). Este driver NAO
 * escreve neles: fronteira de registradores no mesmo periferico.
 * TODO(degrau4): limite de corrente OTG (DCDC +0x52, 0,5–1 A passo
 * 250 mA no downstream) — decidir quem programa, charger ou VBUS.
 */

/* BATIF (smb5-reg.h downstream, INT_RT_STS) */
#define VPH_OV_RT_STS_BIT			BIT(7)
#define BUCK_OC_RT_STS_BIT			BIT(6)
#define BAT_TERMINAL_MISSING_RT_STS_BIT		BIT(5)
#define BAT_THERM_OR_ID_MISSING_RT_STS_BIT	BIT(4)
#define BAT_OV_RT_STS_BIT			BIT(2)
/*
 * BAT_TEMP_RT_STS_BIT (BIT(0)) nao entra no gate: o downstream nao o
 * le em nenhum caminho, semantica nao confirmada. O gate termico usa
 * BATTERY_CHARGER_STATUS_7; a IRQ bat-temp so dispara a reavaliacao.
 */

/* USBIN */
#define APSD_STATUS			(USBIN_OFF + 0x07)
#define APSD_DTC_STATUS_DONE_BIT	BIT(0)
#define QC_CHARGER_BIT			BIT(1)
#define APSD_RESULT_STATUS		(USBIN_OFF + 0x08)
#define APSD_RESULT_STATUS_MASK		GENMASK(6, 0)
#define QC_3P0_BIT			BIT(6)
#define QC_2P0_BIT			BIT(5)
#define FLOAT_CHARGER_BIT		BIT(4)
#define DCP_CHARGER_BIT			BIT(3)
#define CDP_CHARGER_BIT			BIT(2)
#define OCP_CHARGER_BIT			BIT(1)
#define SDP_CHARGER_BIT			BIT(0)
#define USBIN_PLUGIN_RT_STS_BIT		BIT(4)
#define USBIN_OV_RT_STS_BIT		BIT(3)
#define USBIN_UV_RT_STS_BIT		BIT(2)
#define CMD_APSD			(USBIN_OFF + 0x41)
#define APSD_RERUN_BIT			BIT(0)
#define USBIN_ADAPTER_ALLOW_CFG		(USBIN_OFF + 0x60)
#define USBIN_ADAPTER_ALLOW_5V		0	/* enum downstream */
#define USBIN_OPTIONS_1_CFG		(USBIN_OFF + 0x62)
#define HVDCP_AUTH_ALG_EN_CFG_BIT	BIT(6)
#define HVDCP_AUTONOMOUS_MODE_EN_CFG_BIT BIT(5)
#define BC1P2_SRC_DETECT_BIT		BIT(3)
#define HVDCP_EN_BIT			BIT(2)
#define USBIN_LOAD_CFG			(USBIN_OFF + 0x65)
#define ICL_OVERRIDE_AFTER_APSD_BIT	BIT(4)
#define USBIN_CURRENT_LIMIT_CFG		(USBIN_OFF + 0x70)
/*
 * TODO(degrau4): USBIN_AICL_OPTIONS_CFG (+0x80) e os thresholds de
 * AICL (+0x81/+0x84). O downstream PMI632 escreve magicas 0xc7 em
 * AICL_OPTIONS e 0x27 em LOAD_CFG (qpnp-smb5.c, ramo PMI632) sem
 * documentar os bits — NAO copiar magia. Sem AICL configurado, o
 * ICL programado e o teto e a fonte fraca pode colapsar; o
 * workaround weak-adapter do downstream tambem fica de fora.
 * TODO(degrau4): USBIN_OPTIONS_2_CFG (+0x63, float options) —
 * manter o default do bootloader ate confirmar a opcao stock.
 * TODO(degrau4): BC1P2_SRC_DETECT_BIT — o downstream nao o seta
 * no caminho PMI632 (smblib_configure_hvdcp_apsd retorna cedo com
 * pd_not_supported; so o remove/shutdown forca o bit). Deixamos
 * como o bootloader deixou; confirmar em bancada se o APSD roda
 * sem ele no micro-USB.
 */

/* TYPEC (so leitura de modo + IRQ de micro-USB; sem PD/TCPM) */
#define TYPE_C_INTERRUPT_EN_CFG_2	(TYPEC_OFF + 0x60)
#define MICRO_USB_STATE_CHANGE_INT_EN_BIT BIT(5)
#define TYPEC_U_USB_CFG			(TYPEC_OFF + 0x70)
#define EN_MICRO_USB_MODE_BIT		BIT(0)
#define TYPEC_MICRO_USB_MODE		(TYPEC_OFF + 0x73)
#define MICRO_USB_MODE_ONLY_BIT		BIT(0)
/*
 * TODO(degrau4): moisture/water protection (TYPEC +0x72, IRQ
 * typec-or-rid-detect-change) e o workaround
 * MOISTURE_PROTECTION_WA (rev >= 2) do downstream. Fora do minimo.
 */

/* MISC (watchdog) */
#define BARK_BITE_WDOG_PET		(MISC_OFF + 0x43)
#define BARK_BITE_WDOG_PET_BIT		BIT(0)
#define WD_CFG				(MISC_OFF + 0x51)
#define WATCHDOG_TRIGGER_AFP_EN_BIT	BIT(7)
#define BARK_WDOG_INT_EN_BIT		BIT(6)
#define WDOG_TIMER_EN_ON_PLUGIN_BIT	BIT(1)
#define SNARL_BARK_BITE_WD_CFG		(MISC_OFF + 0x53)
#define BITE_WDOG_DISABLE_CHARGING_CFG_BIT BIT(7)
#define BARK_WDOG_TIMEOUT_MASK		GENMASK(3, 2)
#define BITE_WDOG_TIMEOUT_MASK		GENMASK(1, 0)
/*
 * Downstream: bark default 64 s (DEFAULT_WD_BARK_TIME; campo =
 * ilog2(64/16) = 2, shift 2), bite 8 s (BITE_WDOG_TIMEOUT_8S = 3).
 * Divergencia deliberada do degrau 7: bite DESABILITA charging
 * (bit7 = 1; downstream poe 0 porque tem voters/JEITA/step-chg
 * supervisionando). Hang sem pet => charging corta no bite; se o
 * kernel voltar, o wdog_work reavalia os gates e religa.
 * Petamos a cada 16 s (bark/4) via delayed work + na IRQ de bark.
 */
#define WDOG_BARK_FIELD		(2 << 2)	/* 64 s */
#define WDOG_BITE_FIELD		3		/* 8 s */
#define WDOG_PET_INTERVAL_MS	16000
#define APSD_POLL_MS		500
#define APSD_POLL_RETRIES	10
#define APSD_POLL_SLOW_MS	2000
/* Base unica valida: os offsets abaixo assumem CHGR em 0x1000. */
#define PMI632_CHGR_BASE	0x1000

/*
 * Estado todo sob chip->lock (handlers sao threaded, works e psy
 * callbacks dormem). Excecao: leitura de registrador solta em
 * get_property tambem toma o lock, pra cache nao rasgar.
 */
struct pmi632_charger {
	struct device *dev;
	struct regmap *regmap;
	u32 base;			/* base do CHGR (0x1000, validada) */
	struct mutex lock;
	struct power_supply *usb_psy;
	struct power_supply *batt_psy;
	struct regulator *dpdm_reg;	/* opcional, pode ser NULL */
	bool dpdm_enabled;
	int fcc_ua;			/* desejado, ja clampado */
	int fv_uv;			/* desejado, ja clampado */
	int fcc_cap_ua;			/* teto do perfil DT (pre-identidade 500mA) */
	int fv_cap_uv;			/* teto do perfil DT (pre-identidade 4,20V) */
	int icl_user_cap_ua;		/* teto via psy, clampado */
	int icl_apsd_ua;		/* teto desejado pelo tipo BC1.2 */
	int icl_applied_ua;		/* o que foi escrito no HW */
	enum power_supply_usb_type usb_type;
	int apsd_retries;
	bool apsd_pending;
	bool dead;			/* remove/shutdown/erro de probe */
	bool suspended;
	bool probed;			/* probe concluiu: works podem rodar */
	bool ready;			/* limites+wdog ok: gate pode religar */
	bool limits_applied;		/* FCC/FV/ICL escritos por ultimo com sucesso */
	bool wdog_armed;		/* timer do wdog configurado */
	bool charging_enabled;		/* ultimo estado escrito com sucesso */
	u32 gate_reasons;		/* ultimo motivo de gate (log em transicao) */
	int irqs[7];
	bool irq_wake_enabled[7];
	struct delayed_work wdog_work;
	struct delayed_work apsd_work;
};

/* Motivos de gate (so pra log/transicao; a decisao e binaria). */
#define GATE_BAT_MISSING	BIT(0)
#define GATE_BAT_OV		BIT(1)
#define GATE_USBIN_OV		BIT(2)
#define GATE_BAT_TEMP		BIT(3)
#define GATE_VPH_OV		BIT(4)
#define GATE_BUCK_OC		BIT(5)
#define GATE_READ_ERROR		BIT(6)

/* ------------------------------------------------------------------ */
/* Acesso a registradores                                             */
/* ------------------------------------------------------------------ */
static int pmi632_read(struct pmi632_charger *chip, u32 off, u8 *val)
{
	unsigned int tmp;
	int ret;

	ret = regmap_read(chip->regmap, chip->base + off, &tmp);
	if (!ret)
		*val = tmp & 0xff;
	return ret;
}

static int pmi632_write(struct pmi632_charger *chip, u32 off, u8 val)
{
	return regmap_write(chip->regmap, chip->base + off, val);
}

static int pmi632_update(struct pmi632_charger *chip, u32 off,
			 u8 mask, u8 val)
{
	return regmap_update_bits(chip->regmap, chip->base + off,
				  mask, val);
}

/*
 * Escreve um parametro com encoding linear (FCC/FV/ICL), ja
 * clampado pelo chamador aos tetos do A01. O clamp aqui e so o
 * do encoding do silicio, como rede de seguranca.
 */
static int pmi632_set_param(struct pmi632_charger *chip, u32 off,
			    int min_u, int step_u, int val_u)
{
	if (val_u < min_u)
		val_u = min_u;
	return pmi632_write(chip, off, (val_u - min_u) / step_u);
}

static int pmi632_get_param(struct pmi632_charger *chip, u32 off,
			    int min_u, int step_u, int *val_u)
{
	u8 raw;
	int ret;

	ret = pmi632_read(chip, off, &raw);
	if (ret)
		return ret;
	*val_u = min_u + raw * step_u;
	return 0;
}

static bool pmi632_usb_present(struct pmi632_charger *chip)
{
	u8 stat;

	if (pmi632_read(chip, USBIN_OFF + INT_RT_STS_OFF, &stat))
		return false;
	return !!(stat & USBIN_PLUGIN_RT_STS_BIT);
}

/* ------------------------------------------------------------------ */
/* Limites: todo caminho passa pelos clamps daqui                     */
/* ------------------------------------------------------------------ */
static int pmi632_clamp_fcc(struct pmi632_charger *chip, int ua)
{
	/* Teto efetivo: perfil DT, nunca acima do teto duro. */
	int cap = min(chip->fcc_cap_ua, PMI632_FCC_MAX_UA);

	if (ua > cap) {
		dev_warn(chip->dev, "FCC %d uA clampado para %d uA\n",
			 ua, cap);
		ua = cap;
	}
	return max(ua, 0);
}

static int pmi632_clamp_icl(struct pmi632_charger *chip, int ua)
{
	if (ua > PMI632_ICL_MAX_UA) {
		dev_warn(chip->dev, "ICL %d uA clampado para %d uA\n",
			 ua, PMI632_ICL_MAX_UA);
		ua = PMI632_ICL_MAX_UA;
	}
	return max(ua, 0);
}

static int pmi632_clamp_fv(struct pmi632_charger *chip, int uv)
{
	int cap = min(chip->fv_cap_uv, PMI632_FV_MAX_UV);

	if (uv > cap) {
		dev_warn(chip->dev, "FV %d uV clampado para %d uV\n",
			 uv, cap);
		uv = cap;
	}
	return max(uv, FV_MIN_UV);
}

/*
 * Chamado com chip->lock tomado. Candidatos explicitos: nenhum cache
 * (icl_applied, tetos, tipo) muda antes da escrita no HW confirmar.
 * Falha de escrita derruba limits_applied: o gate nao religa charging
 * com limite possivelmente herdado do bootloader ate um apply_limits
 * inteiro passar de novo (wdog_work tenta a cada 16 s).
 */
static int pmi632_apply_icl_locked(struct pmi632_charger *chip,
				   int apsd_ua, int user_cap_ua)
{
	int icl = pmi632_clamp_icl(chip, min(apsd_ua, user_cap_ua));
	int ret;

	ret = pmi632_set_param(chip, USBIN_CURRENT_LIMIT_CFG,
			       ICL_MIN_UA, ICL_STEP_UA, icl);
	if (ret) {
		chip->limits_applied = false;
		return ret;
	}
	chip->icl_applied_ua = icl;
	return 0;
}

static int pmi632_apply_limits_locked(struct pmi632_charger *chip)
{
	int ret;

	ret = pmi632_set_param(chip, CHGR_FAST_CHARGE_CURRENT_CFG,
			       FCC_MIN_UA, FCC_STEP_UA, chip->fcc_ua);
	if (ret)
		goto fail;
	ret = pmi632_set_param(chip, CHGR_FLOAT_VOLTAGE_CFG,
			       FV_MIN_UV, FV_STEP_UV, chip->fv_uv);
	if (ret)
		goto fail;
	ret = pmi632_apply_icl_locked(chip, chip->icl_apsd_ua,
				      chip->icl_user_cap_ua);
	if (ret)
		goto fail;
	chip->limits_applied = true;
	return 0;
fail:
	chip->limits_applied = false;
	return ret;
}

/* ------------------------------------------------------------------ */
/* Enable de charging: unico caminho, sempre com gate                 */
/* ------------------------------------------------------------------ */
/* Lock tomado. Escreve sempre (recupera disable feito pelo bite). */
static int pmi632_charging_set_locked(struct pmi632_charger *chip,
				      bool enable)
{
	int ret;

	ret = pmi632_update(chip, CHARGING_ENABLE_CMD,
			    CHARGING_ENABLE_CMD_BIT,
			    enable ? CHARGING_ENABLE_CMD_BIT : 0);
	if (ret) {
		dev_err(chip->dev, "charging %s falhou: %d\n",
			enable ? "enable" : "disable", ret);
		if (enable)
			chip->charging_enabled = false;
		/* disable falhou: assume que segue ligado (pior caso) */
		return ret;
	}
	chip->charging_enabled = enable;
	return 0;
}

/*
 * Gate pre-enable, so flags de HW ja existentes — nenhum limiar
 * termico/OV inventado. Soft-limit JEITA tambem desliga: nao
 * programamos JEITA_EN nem compensacao, entao zona soft sem perfil
 * stock nao carrega; reavalia periodicamente e religa ao sair dela.
 * Erro de leitura = gate fechado (fail-closed).
 */
static u32 pmi632_gate_reasons_locked(struct pmi632_charger *chip)
{
	u8 batif, status2, status7, usbin;
	u32 reasons = 0;

	if (pmi632_read(chip, BATIF_OFF + INT_RT_STS_OFF, &batif) ||
	    pmi632_read(chip, BATTERY_CHARGER_STATUS_2, &status2) ||
	    pmi632_read(chip, BATTERY_CHARGER_STATUS_7, &status7) ||
	    pmi632_read(chip, USBIN_OFF + INT_RT_STS_OFF, &usbin))
		return GATE_READ_ERROR;

	if (batif & (BAT_TERMINAL_MISSING_RT_STS_BIT |
		     BAT_THERM_OR_ID_MISSING_RT_STS_BIT))
		reasons |= GATE_BAT_MISSING;
	if ((batif & BAT_OV_RT_STS_BIT) ||
	    (status2 & CHARGER_ERROR_BAT_OV_BIT))
		reasons |= GATE_BAT_OV;
	if (usbin & USBIN_OV_RT_STS_BIT)
		reasons |= GATE_USBIN_OV;
	if (status7 & BAT_TEMP_GATE_MASK)
		reasons |= GATE_BAT_TEMP;
	if (batif & VPH_OV_RT_STS_BIT)
		reasons |= GATE_VPH_OV;
	if (batif & BUCK_OC_RT_STS_BIT)
		reasons |= GATE_BUCK_OC;
	return reasons;
}

/*
 * Lock tomado. Retorna true se o estado escrito mudou (chamador
 * notifica psy fora do lock). So religa com probed+ready, sem
 * suspend/dead, limites aplicados e gate limpo; qualquer outro
 * estado forca disable. E chamado no fim do probe, plugin, APSD,
 * IRQs de fault, resume e periodicamente pelo wdog_work — fault
 * (bat-temp/usbin-ov/OV) desliga na IRQ e so religa numa
 * reclassificacao com flags limpas.
 */
static bool pmi632_update_charging_locked(struct pmi632_charger *chip)
{
	bool was = chip->charging_enabled;
	bool want = false;
	u32 reasons = 0;

	if (!chip->dead && !chip->suspended && chip->probed &&
	    chip->ready && chip->limits_applied) {
		reasons = pmi632_gate_reasons_locked(chip);
		want = !reasons;
		if (reasons != chip->gate_reasons) {
			if (reasons)
				dev_warn(chip->dev,
					 "gate de charging fechado: motivos=0x%x\n",
					 reasons);
			else
				dev_info(chip->dev,
					 "gate de charging limpo, religando\n");
		}
	}
	chip->gate_reasons = reasons;
	pmi632_charging_set_locked(chip, want);
	return chip->charging_enabled != was;
}

static void pmi632_notify(struct pmi632_charger *chip)
{
	if (chip->usb_psy)
		power_supply_changed(chip->usb_psy);
	if (chip->batt_psy)
		power_supply_changed(chip->batt_psy);
}

/* ------------------------------------------------------------------ */
/* Watchdog: pet periodico + pet na IRQ de bark                       */
/* ------------------------------------------------------------------ */
static int pmi632_wdog_pet(struct pmi632_charger *chip)
{
	return pmi632_write(chip, BARK_BITE_WDOG_PET,
			    BARK_BITE_WDOG_PET_BIT);
}

/*
 * enable=false desarma o timer (suspend/shutdown/remove: charging
 * ja desligado, bark nao precisa acordar ninguem). O bit de
 * bite-desabilita-charging fica setado sempre, inclusive desarmado,
 * pra nenhum caminho herdar bite permissivo do bootloader.
 */
static int pmi632_wdog_config_locked(struct pmi632_charger *chip,
				     bool enable)
{
	int ret;

	ret = pmi632_update(chip, SNARL_BARK_BITE_WD_CFG,
			    BITE_WDOG_DISABLE_CHARGING_CFG_BIT |
			    BARK_WDOG_TIMEOUT_MASK | BITE_WDOG_TIMEOUT_MASK,
			    BITE_WDOG_DISABLE_CHARGING_CFG_BIT |
			    WDOG_BARK_FIELD | WDOG_BITE_FIELD);
	if (ret)
		return ret;

	ret = pmi632_update(chip, WD_CFG,
			    WATCHDOG_TRIGGER_AFP_EN_BIT |
			    WDOG_TIMER_EN_ON_PLUGIN_BIT |
			    BARK_WDOG_INT_EN_BIT,
			    enable ? (WDOG_TIMER_EN_ON_PLUGIN_BIT |
				      BARK_WDOG_INT_EN_BIT) : 0);
	if (ret)
		return ret;
	chip->wdog_armed = enable;
	return 0;
}

/*
 * Supervisao periodica (16 s = bark/4), tudo sob lock: pet, retry de
 * config/limites que falharam, e reavaliacao do gate (religa apos
 * bite ou fault limpo; desliga se fault novo apareceu sem IRQ).
 * Nao reagenda se dead/suspended — resume reagenda. O check+schedule
 * sob o mesmo lock que o teardown usa pra setar dead e o que impede
 * work orfao apos cancel_delayed_work_sync (UAF).
 */
static void pmi632_wdog_work(struct work_struct *work)
{
	struct pmi632_charger *chip = container_of(to_delayed_work(work),
					struct pmi632_charger, wdog_work);
	bool changed = false;
	int ret;

	mutex_lock(&chip->lock);
	if (chip->dead || chip->suspended || !chip->probed)
		goto out;

	if (!chip->wdog_armed) {
		ret = pmi632_wdog_config_locked(chip, true);
		if (ret)
			dev_warn(chip->dev,
				 "retry config watchdog falhou: %d\n", ret);
	}
	if (!chip->limits_applied) {
		ret = pmi632_apply_limits_locked(chip);
		if (ret)
			dev_warn(chip->dev,
				 "retry aplicar limites falhou: %d\n", ret);
	}
	if (chip->wdog_armed && chip->limits_applied)
		chip->ready = true;

	if (pmi632_usb_present(chip)) {
		ret = pmi632_wdog_pet(chip);
		if (ret)
			dev_warn(chip->dev, "pet do watchdog falhou: %d\n",
				 ret);
	}
	changed = pmi632_update_charging_locked(chip);
	schedule_delayed_work(&chip->wdog_work,
			      msecs_to_jiffies(WDOG_PET_INTERVAL_MS));
out:
	mutex_unlock(&chip->lock);
	if (changed)
		pmi632_notify(chip);
}

/* ------------------------------------------------------------------ */
/* APSD / BC1.2                                                       */
/* ------------------------------------------------------------------ */
/*
 * Mapa APSD -> ICL, conservador. O downstream usa DCP 1,8-2,0 A e
 * CDP 1,5 A (smb5-lib.h, hacks HS70) — aqui tudo clampado a 1,0 A.
 * Float e desconhecido ficam em 500 mA. Bits QC sao tratados como
 * DCP comum: HVDCP esta desligado, a tensao fica em 5 V.
 *
 * Anti-stale: toda (re)classificacao comeca derrubando o ICL pro
 * piso SDP e zerando o tipo sob lock; o work so comita
 * tipo/ICL apos DONE + presenca reconfirmada + escrita no HW ok.
 * Sem DONE, poll 500 ms x10 e depois 2 s enquanto plugado (nunca
 * desiste pra um tipo velho; piso seguro enquanto nao classifica).
 */
static void pmi632_apsd_work(struct work_struct *work)
{
	struct pmi632_charger *chip = container_of(to_delayed_work(work),
					struct pmi632_charger, apsd_work);
	enum power_supply_usb_type type = POWER_SUPPLY_USB_TYPE_UNKNOWN;
	int icl = PMI632_ICL_SDP_UA;
	u8 apsd_stat, result;
	bool changed = false;
	bool notify = false;
	int ret;

	mutex_lock(&chip->lock);
	if (chip->dead || chip->suspended || !chip->apsd_pending)
		goto out;

	if (!pmi632_usb_present(chip)) {
		/* Unplug sem IRQ (ou IRQ atrasada): limpa classificacao. */
		chip->apsd_pending = false;
		chip->usb_type = POWER_SUPPLY_USB_TYPE_UNKNOWN;
		chip->icl_apsd_ua = PMI632_ICL_SDP_UA;
		ret = pmi632_apply_icl_locked(chip, chip->icl_apsd_ua,
					      chip->icl_user_cap_ua);
		if (ret)
			dev_warn(chip->dev,
				 "ICL piso no unplug (work) falhou: %d\n", ret);
		changed = pmi632_update_charging_locked(chip);
		notify = true;
		goto out;
	}

	if (pmi632_read(chip, APSD_STATUS, &apsd_stat) ||
	    pmi632_read(chip, APSD_RESULT_STATUS, &result) ||
	    !(apsd_stat & APSD_DTC_STATUS_DONE_BIT)) {
		chip->apsd_retries++;
		if (chip->apsd_retries == APSD_POLL_RETRIES)
			dev_warn(chip->dev,
				 "APSD sem DONE apos %d polls; segue em %d uA e poll lento\n",
				 APSD_POLL_RETRIES, PMI632_ICL_SDP_UA);
		schedule_delayed_work(&chip->apsd_work,
			msecs_to_jiffies(chip->apsd_retries <
					 APSD_POLL_RETRIES ?
					 APSD_POLL_MS : APSD_POLL_SLOW_MS));
		goto out;
	}

	result &= APSD_RESULT_STATUS_MASK;
	if (result & (DCP_CHARGER_BIT | OCP_CHARGER_BIT)) {
		type = POWER_SUPPLY_USB_TYPE_DCP;
		icl = PMI632_ICL_DCP_UA;
	} else if (result & CDP_CHARGER_BIT) {
		type = POWER_SUPPLY_USB_TYPE_CDP;
		icl = PMI632_ICL_DCP_UA;
	} else if (result & SDP_CHARGER_BIT) {
		type = POWER_SUPPLY_USB_TYPE_SDP;
		icl = PMI632_ICL_SDP_UA;
	} else if (result & FLOAT_CHARGER_BIT) {
		/* 5.10 nao tem USB_TYPE_FLOAT; reporta UNKNOWN. */
		type = POWER_SUPPLY_USB_TYPE_UNKNOWN;
		icl = PMI632_ICL_SDP_UA;
	}
	if (apsd_stat & QC_CHARGER_BIT)
		dev_info(chip->dev,
			 "fonte QC detectada; HVDCP desligado, fica em 5 V\n");

	/* Cabo pode ter saido entre ler resultado e aplicar. */
	if (!pmi632_usb_present(chip)) {
		schedule_delayed_work(&chip->apsd_work, 0);
		goto out;
	}

	chip->icl_apsd_ua = icl;
	ret = pmi632_apply_icl_locked(chip, icl, chip->icl_user_cap_ua);
	if (ret) {
		/*
		 * Escrita falhou: tipo NAO comita, charging desliga
		 * (limits_applied caiu) e tenta de novo; wdog_work
		 * tambem reaplica limites.
		 */
		dev_warn(chip->dev, "aplicar ICL APSD falhou: %d\n", ret);
		changed = pmi632_update_charging_locked(chip);
		schedule_delayed_work(&chip->apsd_work,
				      msecs_to_jiffies(APSD_POLL_MS));
		notify = true;
		goto out;
	}
	chip->usb_type = type;
	chip->apsd_pending = false;
	chip->apsd_retries = 0;
	dev_info(chip->dev, "APSD: tipo=%d ICL=%d uA\n", type,
		 chip->icl_applied_ua);
	changed = pmi632_update_charging_locked(chip);
	notify = true;
out:
	mutex_unlock(&chip->lock);
	if (notify || changed)
		pmi632_notify(chip);
}

/* Lock tomado. Cache dpdm_enabled so muda apos regulator confirmar. */
static int pmi632_dpdm_set_locked(struct pmi632_charger *chip, bool enable)
{
	int ret = 0;

	/*
	 * DPDM e o regulador do PHY USB (downstream: dpdm-supply =
	 * <&qusb_phy>) que alimenta D+/D- para o APSD. Opcional aqui:
	 * sem ele no DT, assumimos que o PHY ja esta alimentado.
	 */
	if (!chip->dpdm_reg || chip->dpdm_enabled == enable)
		return 0;
	if (enable)
		ret = regulator_enable(chip->dpdm_reg);
	else
		ret = regulator_disable(chip->dpdm_reg);
	if (!ret)
		chip->dpdm_enabled = enable;
	else
		dev_warn(chip->dev, "dpdm %s falhou: %d\n",
			 enable ? "enable" : "disable", ret);
	return ret;
}

/*
 * Lock tomado; retorna true se deve notificar psy fora do lock.
 * Usado por plugin IRQ, resume e fim do probe (probed/ready ainda
 * falsos no probe: gate mantem charging desligado ate o fim).
 */
static bool pmi632_plugin_handle_locked(struct pmi632_charger *chip)
{
	int ret;

	if (chip->dead || chip->suspended)
		return false;

	chip->apsd_retries = 0;
	chip->usb_type = POWER_SUPPLY_USB_TYPE_UNKNOWN;
	chip->icl_apsd_ua = PMI632_ICL_SDP_UA;

	if (pmi632_usb_present(chip)) {
		chip->apsd_pending = true;
		/* Piso seguro ate o APSD reclassificar esta fonte. */
		ret = pmi632_apply_icl_locked(chip, chip->icl_apsd_ua,
					      chip->icl_user_cap_ua);
		if (ret)
			dev_warn(chip->dev,
				 "ICL piso no plugin falhou: %d (charging desliga)\n",
				 ret);
		pmi632_dpdm_set_locked(chip, true);
		ret = pmi632_update(chip, CMD_APSD, APSD_RERUN_BIT,
				    APSD_RERUN_BIT);
		if (ret)
			dev_warn(chip->dev, "rerun APSD falhou: %d\n", ret);
		mod_delayed_work(system_wq, &chip->apsd_work,
				 msecs_to_jiffies(APSD_POLL_MS));
		ret = pmi632_wdog_pet(chip);
		if (ret)
			dev_warn(chip->dev, "pet no plugin falhou: %d\n",
				 ret);
	} else {
		chip->apsd_pending = false;
		ret = pmi632_apply_icl_locked(chip, chip->icl_apsd_ua,
					      chip->icl_user_cap_ua);
		if (ret)
			dev_warn(chip->dev,
				 "ICL piso no unplug falhou: %d\n", ret);
		pmi632_dpdm_set_locked(chip, false);
	}
	pmi632_update_charging_locked(chip);
	return true;
}

/* ------------------------------------------------------------------ */
/* IRQs (nomes do downstream pmi632.dtsi)                             */
/* ------------------------------------------------------------------ */
/*
 * Todos threaded: tomam chip->lock, checam dead/suspended antes de
 * agendar work ou escrever HW. Teardown poe dead sob lock, depois
 * disable_irq (espera handler em voo) e so entao cancela works —
 * handler nenhum agenda work depois do cancel (UAF).
 */
static irqreturn_t pmi632_plugin_irq(int irq, void *data)
{
	struct pmi632_charger *chip = data;
	bool notify;

	mutex_lock(&chip->lock);
	notify = pmi632_plugin_handle_locked(chip);
	mutex_unlock(&chip->lock);
	if (notify)
		pmi632_notify(chip);
	return IRQ_HANDLED;
}

static irqreturn_t pmi632_src_change_irq(int irq, void *data)
{
	struct pmi632_charger *chip = data;
	bool notify = false;
	int ret;

	/*
	 * Fonte mudou: classificacao velha nao vale. Derruba pro piso
	 * e reclassifica ja (src-change tambem sinaliza APSD done no
	 * downstream; o work le DONE e comita, ou polla).
	 */
	mutex_lock(&chip->lock);
	if (!chip->dead && !chip->suspended &&
	    pmi632_usb_present(chip)) {
		chip->apsd_retries = 0;
		chip->apsd_pending = true;
		chip->usb_type = POWER_SUPPLY_USB_TYPE_UNKNOWN;
		chip->icl_apsd_ua = PMI632_ICL_SDP_UA;
		ret = pmi632_apply_icl_locked(chip, chip->icl_apsd_ua,
					      chip->icl_user_cap_ua);
		if (ret)
			dev_warn(chip->dev,
				 "ICL piso no src-change falhou: %d\n", ret);
		mod_delayed_work(system_wq, &chip->apsd_work, 0);
		pmi632_update_charging_locked(chip);
		notify = true;
	}
	mutex_unlock(&chip->lock);
	if (notify)
		pmi632_notify(chip);
	return IRQ_HANDLED;
}

static irqreturn_t pmi632_wdog_bark_irq(int irq, void *data)
{
	struct pmi632_charger *chip = data;
	bool changed = false;

	mutex_lock(&chip->lock);
	if (!chip->dead && !chip->suspended) {
		/* Bark = pet atrasou; peta e reavalia gate (bite em 8 s). */
		if (pmi632_wdog_pet(chip))
			dev_warn(chip->dev, "pet na IRQ de bark falhou\n");
		changed = pmi632_update_charging_locked(chip);
	}
	mutex_unlock(&chip->lock);
	if (changed)
		pmi632_notify(chip);
	return IRQ_HANDLED;
}

static irqreturn_t pmi632_changed_irq(int irq, void *data)
{
	struct pmi632_charger *chip = data;

	/*
	 * chg-state-change / usbin-ov / usbin-uv / bat-temp: reavalia o
	 * gate na hora. usbin-ov e bat-temp com flag ativa desligam
	 * charging aqui e so religam numa reclassificacao limpa
	 * (IRQ de retorno, plugin, resume ou wdog_work periodico).
	 */
	mutex_lock(&chip->lock);
	if (!chip->dead && !chip->suspended)
		pmi632_update_charging_locked(chip);
	mutex_unlock(&chip->lock);
	pmi632_notify(chip);
	return IRQ_HANDLED;
}

struct pmi632_irq {
	const char *name;
	irq_handler_t handler;
	bool required;
	bool wake;
};

/*
 * Wake enxuto de proposito: em suspend charging fica DESLIGADO e o
 * timer do wdog desarmado, entao bark/src-change/chg-state/uv/ov nao
 * precisam acordar o SoC (downstream acorda porque carrega suspenso).
 * Plugin acorda pra retomar carga; bat-temp acorda por seguranca
 * termica mesmo sem carregar. Resume reavalia tudo do zero.
 */
static const struct pmi632_irq pmi632_irqs[] = {
	{ "usbin-plugin",	pmi632_plugin_irq,	true,	true },
	{ "wdog-bark",		pmi632_wdog_bark_irq,	true,	false },
	{ "usbin-src-change",	pmi632_src_change_irq,	false,	false },
	{ "chg-state-change",	pmi632_changed_irq,	false,	false },
	{ "usbin-ov",		pmi632_changed_irq,	false,	false },
	{ "usbin-uv",		pmi632_changed_irq,	false,	false },
	{ "bat-temp",		pmi632_changed_irq,	false,	true },
	/*
	 * TODO: wdog-snarl, aicl-done/aicl-fail, usbin-icl-change,
	 * bat-ov/bat-low/bat-terminal-missing (gate ja le as flags RT
	 * periodicamente), typec-or-rid-detect-change (moisture).
	 */
};

static int pmi632_request_irqs(struct platform_device *pdev,
			       struct pmi632_charger *chip)
{
	unsigned int i;
	int irq, ret;

	BUILD_BUG_ON(ARRAY_SIZE(pmi632_irqs) != ARRAY_SIZE(chip->irqs));
	for (i = 0; i < ARRAY_SIZE(pmi632_irqs); i++) {
		irq = platform_get_irq_byname_optional(pdev,
						pmi632_irqs[i].name);
		if (irq < 0) {
			if (pmi632_irqs[i].required) {
				dev_err(chip->dev, "IRQ %s ausente no DT\n",
					pmi632_irqs[i].name);
				return irq;
			}
			continue;
		}
		ret = devm_request_threaded_irq(chip->dev, irq, NULL,
						pmi632_irqs[i].handler,
						IRQF_ONESHOT,
						pmi632_irqs[i].name, chip);
		if (ret) {
			dev_err(chip->dev, "IRQ %s: %d\n",
				pmi632_irqs[i].name, ret);
			return ret;
		}
		chip->irqs[i] = irq;
		if (pmi632_irqs[i].wake) {
			ret = enable_irq_wake(irq);
			if (ret)
				/*
				 * Nao fatal: suspend desliga charging de
				 * qualquer jeito; so perde acordar por
				 * esta IRQ (plugin/bat-temp).
				 */
				dev_warn(chip->dev,
					 "enable_irq_wake %s falhou: %d\n",
					 pmi632_irqs[i].name, ret);
			else
				chip->irq_wake_enabled[i] = true;
		}
	}
	return 0;
}

/*
 * Balanceia wake e impede handler novo/em voo. Chamado com dead ja
 * setado sob lock (e lock solto aqui: disable_irq espera handler,
 * que tenta pegar o lock — segurar o lock aqui deadlocka).
 */
static void pmi632_teardown_irqs(struct pmi632_charger *chip)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(pmi632_irqs); i++) {
		if (!chip->irqs[i])
			continue;
		disable_irq(chip->irqs[i]);
		if (chip->irq_wake_enabled[i]) {
			disable_irq_wake(chip->irqs[i]);
			chip->irq_wake_enabled[i] = false;
		}
		chip->irqs[i] = 0;
	}
}

/* ------------------------------------------------------------------ */
/* power_supply "usb"                                                 */
/* ------------------------------------------------------------------ */
static enum power_supply_property pmi632_usb_props[] = {
	POWER_SUPPLY_PROP_PRESENT,
	POWER_SUPPLY_PROP_ONLINE,
	POWER_SUPPLY_PROP_USB_TYPE,
	POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT,
	POWER_SUPPLY_PROP_CURRENT_MAX,
};

static int pmi632_usb_get_prop(struct power_supply *psy,
			       enum power_supply_property psp,
			       union power_supply_propval *val)
{
	struct pmi632_charger *chip = power_supply_get_drvdata(psy);
	u8 stat;
	int ret = 0;

	mutex_lock(&chip->lock);
	if (chip->dead) {
		ret = -ENODEV;
		goto out;
	}
	switch (psp) {
	case POWER_SUPPLY_PROP_PRESENT:
		val->intval = pmi632_usb_present(chip);
		break;
	case POWER_SUPPLY_PROP_ONLINE:
		/* Downstream: USE_USBIN + fonte valida. */
		ret = pmi632_read(chip, POWER_PATH_STATUS, &stat);
		if (!ret)
			val->intval = !!(stat & USE_USBIN_BIT) &&
				      !!(stat & VALID_INPUT_POWER_SOURCE_BIT);
		break;
	case POWER_SUPPLY_PROP_USB_TYPE:
		val->intval = chip->usb_type;
		break;
	case POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT:
		val->intval = chip->icl_applied_ua;
		break;
	case POWER_SUPPLY_PROP_CURRENT_MAX:
		/* ICL assentado no DCDC (downstream: icl_stat). */
		ret = pmi632_get_param(chip, ICL_STATUS,
				       ICL_MIN_UA, ICL_STEP_UA,
				       &val->intval);
		break;
	default:
		ret = -EINVAL;
		break;
	}
out:
	mutex_unlock(&chip->lock);
	return ret;
}

static int pmi632_usb_set_prop(struct power_supply *psy,
			       enum power_supply_property psp,
			       const union power_supply_propval *val)
{
	struct pmi632_charger *chip = power_supply_get_drvdata(psy);
	int candidate, ret;

	if (psp != POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT)
		return -EINVAL;
	mutex_lock(&chip->lock);
	if (chip->dead) {
		mutex_unlock(&chip->lock);
		return -ENODEV;
	}
	candidate = pmi632_clamp_icl(chip, val->intval);
	ret = pmi632_apply_icl_locked(chip, chip->icl_apsd_ua, candidate);
	if (!ret)
		chip->icl_user_cap_ua = candidate;
	/*
	 * Sucesso: gate reavalia com teto novo. Falha: cache mantem o
	 * velho, limits_applied caiu e o gate desliga charging ate
	 * apply_limits passar de novo (wdog_work).
	 */
	pmi632_update_charging_locked(chip);
	mutex_unlock(&chip->lock);
	return ret;
}

static int pmi632_usb_writeable(struct power_supply *psy,
				enum power_supply_property psp)
{
	return psp == POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT;
}

static const enum power_supply_usb_type pmi632_usb_types[] = {
	POWER_SUPPLY_USB_TYPE_UNKNOWN,
	POWER_SUPPLY_USB_TYPE_SDP,
	POWER_SUPPLY_USB_TYPE_DCP,
	POWER_SUPPLY_USB_TYPE_CDP,
};

static const struct power_supply_desc pmi632_usb_desc = {
	.name = "usb",
	.type = POWER_SUPPLY_TYPE_USB,
	.usb_types = pmi632_usb_types,
	.num_usb_types = ARRAY_SIZE(pmi632_usb_types),
	.properties = pmi632_usb_props,
	.num_properties = ARRAY_SIZE(pmi632_usb_props),
	.get_property = pmi632_usb_get_prop,
	.set_property = pmi632_usb_set_prop,
	.property_is_writeable = pmi632_usb_writeable,
};

/* ------------------------------------------------------------------ */
/* power_supply "battery" (minimo; gauge e outra frente)              */
/* ------------------------------------------------------------------ */
static enum power_supply_property pmi632_batt_props[] = {
	POWER_SUPPLY_PROP_PRESENT,
	/*
	 * ONLINE tambem aqui: usb e battery compartilham o of_node do
	 * charger, entao o supplied_from do QG pode casar com qualquer
	 * um dos dois; am_i_supplied() precisa funcionar nos dois.
	 */
	POWER_SUPPLY_PROP_ONLINE,
	POWER_SUPPLY_PROP_STATUS,
	POWER_SUPPLY_PROP_HEALTH,
	POWER_SUPPLY_PROP_CHARGE_TYPE,
	POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT,
	POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT_MAX,
	POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE,
	POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE_MAX,
	/*
	 * TODO(degrau4/qg): CAPACITY, VOLTAGE_NOW, CURRENT_NOW, TEMP
	 * vem do QGauge. Nao declarar aqui para nao publicar numero
	 * inventado; quando o qg registrar o "battery", este psy sai.
	 */
};

static int pmi632_batt_status(struct pmi632_charger *chip, int *status)
{
	u8 stat, en;
	int ret;
	bool online = pmi632_usb_present(chip);

	ret = pmi632_read(chip, BATTERY_CHARGER_STATUS_1, &stat);
	if (ret)
		return ret;
	stat &= BATTERY_CHARGER_STATUS_MASK;

	/* Mapa simplificado do smblib_get_prop_batt_status. */
	if (!online) {
		*status = (stat == CHG_TERMINATE || stat == CHG_INHIBIT) ?
			POWER_SUPPLY_STATUS_FULL :
			POWER_SUPPLY_STATUS_DISCHARGING;
		return 0;
	}
	switch (stat) {
	case CHG_TRICKLE:
	case CHG_PRE:
	case CHG_FULLON:
	case CHG_TAPER:
		*status = POWER_SUPPLY_STATUS_CHARGING;
		break;
	case CHG_TERMINATE:
	case CHG_INHIBIT:
		*status = POWER_SUPPLY_STATUS_FULL;
		break;
	case CHG_DISABLE:
	case CHG_PAUSE:
		*status = POWER_SUPPLY_STATUS_NOT_CHARGING;
		break;
	default:
		*status = POWER_SUPPLY_STATUS_UNKNOWN;
		break;
	}
	if (*status == POWER_SUPPLY_STATUS_CHARGING &&
	    !pmi632_read(chip, BATTERY_CHARGER_STATUS_5, &en) &&
	    !(en & (ENABLE_TRICKLE_BIT | ENABLE_PRE_CHARGING_BIT |
		    ENABLE_FULLON_MODE_BIT)))
		*status = POWER_SUPPLY_STATUS_NOT_CHARGING;
	return 0;
}

/* Lock tomado. Health so de flags de HW, igual ao downstream. */
static int pmi632_batt_health_locked(struct pmi632_charger *chip,
				     int *health)
{
	u8 batif, status2, status7;
	int ret;

	ret = pmi632_read(chip, BATIF_OFF + INT_RT_STS_OFF, &batif);
	if (ret)
		return ret;
	ret = pmi632_read(chip, BATTERY_CHARGER_STATUS_2, &status2);
	if (ret)
		return ret;
	ret = pmi632_read(chip, BATTERY_CHARGER_STATUS_7, &status7);
	if (ret)
		return ret;

	if (batif & (BAT_TERMINAL_MISSING_RT_STS_BIT |
		     BAT_THERM_OR_ID_MISSING_RT_STS_BIT))
		*health = POWER_SUPPLY_HEALTH_UNKNOWN;
	else if ((batif & BAT_OV_RT_STS_BIT) ||
		 (status2 & CHARGER_ERROR_BAT_OV_BIT))
		*health = POWER_SUPPLY_HEALTH_OVERVOLTAGE;
	else if (status7 & (BAT_TEMP_TOO_HOT_BIT |
			    BAT_TEMP_TOO_HOT_AFP_BIT))
		*health = POWER_SUPPLY_HEALTH_OVERHEAT;
	else if (status7 & (BAT_TEMP_TOO_COLD_BIT |
			    BAT_TEMP_TOO_COLD_AFP_BIT))
		*health = POWER_SUPPLY_HEALTH_COLD;
	else if (status7 & BAT_TEMP_HOT_SOFT_BIT)
		*health = POWER_SUPPLY_HEALTH_WARM;
	else if (status7 & BAT_TEMP_COLD_SOFT_BIT)
		*health = POWER_SUPPLY_HEALTH_COOL;
	else
		*health = POWER_SUPPLY_HEALTH_GOOD;
	return 0;
}

static int pmi632_batt_get_prop(struct power_supply *psy,
				enum power_supply_property psp,
				union power_supply_propval *val)
{
	struct pmi632_charger *chip = power_supply_get_drvdata(psy);
	u8 stat;
	int ret = 0;

	mutex_lock(&chip->lock);
	if (chip->dead) {
		ret = -ENODEV;
		goto out;
	}
	switch (psp) {
	case POWER_SUPPLY_PROP_PRESENT:
		ret = pmi632_read(chip, BATIF_OFF + INT_RT_STS_OFF, &stat);
		if (!ret)
			val->intval =
				!(stat & (BAT_THERM_OR_ID_MISSING_RT_STS_BIT |
					  BAT_TERMINAL_MISSING_RT_STS_BIT));
		break;
	case POWER_SUPPLY_PROP_ONLINE:
		ret = pmi632_read(chip, POWER_PATH_STATUS, &stat);
		if (!ret)
			val->intval = !!(stat & USE_USBIN_BIT) &&
				      !!(stat & VALID_INPUT_POWER_SOURCE_BIT);
		break;
	case POWER_SUPPLY_PROP_STATUS:
		ret = pmi632_batt_status(chip, &val->intval);
		break;
	case POWER_SUPPLY_PROP_HEALTH:
		ret = pmi632_batt_health_locked(chip, &val->intval);
		break;
	case POWER_SUPPLY_PROP_CHARGE_TYPE:
		ret = pmi632_read(chip, BATTERY_CHARGER_STATUS_1, &stat);
		if (ret)
			break;
		switch (stat & BATTERY_CHARGER_STATUS_MASK) {
		case CHG_TRICKLE:
		case CHG_PRE:
			val->intval = POWER_SUPPLY_CHARGE_TYPE_TRICKLE;
			break;
		case CHG_FULLON:
			val->intval = POWER_SUPPLY_CHARGE_TYPE_FAST;
			break;
		case CHG_TAPER:
			val->intval = POWER_SUPPLY_CHARGE_TYPE_TAPER;
			break;
		default:
			val->intval = POWER_SUPPLY_CHARGE_TYPE_NONE;
			break;
		}
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT:
		val->intval = chip->fcc_ua;
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT_MAX:
		val->intval = min(chip->fcc_cap_ua, PMI632_FCC_MAX_UA);
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE:
		val->intval = chip->fv_uv;
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE_MAX:
		val->intval = min(chip->fv_cap_uv, PMI632_FV_MAX_UV);
		break;
	default:
		ret = -EINVAL;
		break;
	}
out:
	mutex_unlock(&chip->lock);
	return ret;
}

static int pmi632_batt_set_prop(struct power_supply *psy,
				enum power_supply_property psp,
				const union power_supply_propval *val)
{
	struct pmi632_charger *chip = power_supply_get_drvdata(psy);
	int candidate, ret = 0;

	mutex_lock(&chip->lock);
	if (chip->dead) {
		mutex_unlock(&chip->lock);
		return -ENODEV;
	}
	/* Cache so comita depois da escrita confirmar no HW. */
	switch (psp) {
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT:
		candidate = pmi632_clamp_fcc(chip, val->intval);
		ret = pmi632_set_param(chip, CHGR_FAST_CHARGE_CURRENT_CFG,
				       FCC_MIN_UA, FCC_STEP_UA, candidate);
		if (!ret)
			chip->fcc_ua = candidate;
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE:
		candidate = pmi632_clamp_fv(chip, val->intval);
		ret = pmi632_set_param(chip, CHGR_FLOAT_VOLTAGE_CFG,
				       FV_MIN_UV, FV_STEP_UV, candidate);
		if (!ret)
			chip->fv_uv = candidate;
		break;
	default:
		ret = -EINVAL;
		break;
	}
	if (ret && ret != -EINVAL) {
		/* Limite no HW incerto: gate fecha ate reaplicar tudo. */
		chip->limits_applied = false;
		pmi632_update_charging_locked(chip);
	}
	mutex_unlock(&chip->lock);
	return ret;
}

static int pmi632_batt_writeable(struct power_supply *psy,
				 enum power_supply_property psp)
{
	return psp == POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT ||
	       psp == POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE;
}

static const struct power_supply_desc pmi632_batt_desc = {
	.name = "battery",
	.type = POWER_SUPPLY_TYPE_BATTERY,
	.properties = pmi632_batt_props,
	.num_properties = ARRAY_SIZE(pmi632_batt_props),
	.get_property = pmi632_batt_get_prop,
	.set_property = pmi632_batt_set_prop,
	.property_is_writeable = pmi632_batt_writeable,
};

/* ------------------------------------------------------------------ */
/* Init de hardware                                                   */
/* ------------------------------------------------------------------ */
static int pmi632_hw_init(struct pmi632_charger *chip)
{
	u8 type, subtype, mode;
	int ret;

	/*
	 * Identidade do periferico CHGR: so loga. Os valores esperados
	 * de type/subtype do bloco SMB5 nao foram confirmados no
	 * downstream (la quem identifica e o qpnp-revid do PMIC,
	 * subtype 0x25 do PMI632) — nao inventar gate.
	 * TODO(degrau4): confirmar type/subtype do CHGR em bancada ou
	 * via frente de identidade e so entao recusar hardware errado.
	 */
	if (!pmi632_read(chip, CHGR_OFF + PERPH_TYPE_OFF, &type) &&
	    !pmi632_read(chip, CHGR_OFF + PERPH_SUBTYPE_OFF, &subtype))
		dev_info(chip->dev, "CHGR type=0x%02x subtype=0x%02x\n",
			 type, subtype);

	/*
	 * Sem HVDCP/QC/AFC: desliga enable, auth e autonomo, e trava
	 * o adapter allow em 5 V. (Downstream SDM439: HVDCP_EN = 0;
	 * os outros dois bits sao cinto-e-suspensorio com bits
	 * confirmados no smb5-reg.h.)
	 */
	ret = pmi632_update(chip, USBIN_OPTIONS_1_CFG,
			    HVDCP_AUTH_ALG_EN_CFG_BIT |
			    HVDCP_AUTONOMOUS_MODE_EN_CFG_BIT |
			    HVDCP_EN_BIT, 0);
	if (ret)
		return ret;
	ret = pmi632_write(chip, USBIN_ADAPTER_ALLOW_CFG,
			   USBIN_ADAPTER_ALLOW_5V);
	if (ret)
		return ret;

	/* ICL sem override pos-APSD: quem manda e o nosso teto. */
	ret = pmi632_update(chip, USBIN_LOAD_CFG,
			    ICL_OVERRIDE_AFTER_APSD_BIT, 0);
	if (ret)
		return ret;

	/*
	 * Micro-USB: loga o modo e habilita a IRQ de mudanca de
	 * estado (downstream smb5_configure_micro_usb). Nao forca
	 * modo nenhum: quem define o conector e a placa/DTBO.
	 */
	if (!pmi632_read(chip, TYPEC_MICRO_USB_MODE, &mode))
		dev_info(chip->dev, "micro-USB mode reg=0x%02x\n", mode);
	ret = pmi632_update(chip, TYPE_C_INTERRUPT_EN_CFG_2,
			    MICRO_USB_STATE_CHANGE_INT_EN_BIT,
			    MICRO_USB_STATE_CHANGE_INT_EN_BIT);
	if (ret)
		return ret;

	mutex_lock(&chip->lock);
	ret = pmi632_wdog_config_locked(chip, true);
	mutex_unlock(&chip->lock);
	if (ret)
		return ret;

	/*
	 * TODO(degrau4): JEITA de hardware (CHGR +0x90..), iterm
	 * (CHGR +0x67..+0x6a, escala 1525 do PMI632), recharge
	 * threshold, AICL, mitigation termica, flash-disable por SOC.
	 * Tudo isso depende do perfil stock; sem ele, default do
	 * bootloader + tetos duros acima. Nao e estado final.
	 */
	return 0;
}

/*
 * Perfil de bateria via monitored-battery (simple-battery), se o
 * DT trouxer. Valores do DT so podem ABAIXAR os tetos.
 */
static void pmi632_read_battery_info(struct pmi632_charger *chip)
{
	struct power_supply_battery_info info;
	int ret;

	chip->fcc_ua = PMI632_FCC_DEFAULT_UA;
	chip->fv_uv = PMI632_FV_DEFAULT_UV;

	ret = power_supply_get_battery_info(chip->batt_psy, &info);
	if (ret) {
		dev_warn(chip->dev,
			 "sem monitored-battery (%d): FCC=%d uA FV=%d uV (TODO perfil stock)\n",
			 ret, chip->fcc_ua, chip->fv_uv);
		return;
	}
	/* So os tetos interessam; tabelas OCV sao do QG. */
	/* Degrau 7 B1: perfil DT so ABAIXA tetos. Subir cap exige
	 * identidade confirmada, em mudanca separada — nunca via DT. */
	if (info.constant_charge_current_max_ua > 0)
		chip->fcc_cap_ua = min3(chip->fcc_cap_ua,
					info.constant_charge_current_max_ua,
					PMI632_FCC_MAX_UA);
	if (info.constant_charge_voltage_max_uv > 0)
		chip->fv_cap_uv = min3(chip->fv_cap_uv,
				       info.constant_charge_voltage_max_uv,
				       PMI632_FV_MAX_UV);
	chip->fcc_ua = pmi632_clamp_fcc(chip, chip->fcc_cap_ua);
	chip->fv_uv = pmi632_clamp_fv(chip, chip->fv_cap_uv);
	power_supply_put_battery_info(chip->batt_psy, &info);
	dev_info(chip->dev, "perfil DT: FCC=%d uA FV=%d uV (clampados)\n",
		 chip->fcc_ua, chip->fv_uv);
}

/* ------------------------------------------------------------------ */
/* Probe / remove / PM                                                */
/* ------------------------------------------------------------------ */
/*
 * Teardown comum (erro de probe e remove): dead sob lock primeiro
 * (handlers/works/set_prop param de agendar/escrever), IRQs fora sem
 * segurar o lock, works cancelados, e so entao HW pro estado seguro
 * conferindo cada erro. Retorna o primeiro erro de HW.
 */
static int pmi632_teardown(struct pmi632_charger *chip)
{
	int ret, first = 0;

	mutex_lock(&chip->lock);
	chip->dead = true;
	chip->ready = false;
	chip->apsd_pending = false;
	mutex_unlock(&chip->lock);

	pmi632_teardown_irqs(chip);
	cancel_delayed_work_sync(&chip->wdog_work);
	cancel_delayed_work_sync(&chip->apsd_work);

	mutex_lock(&chip->lock);
	ret = pmi632_charging_set_locked(chip, false);
	if (ret && !first)
		first = ret;
	if (!ret) {
		ret = pmi632_wdog_config_locked(chip, false);
		if (ret && !first)
			first = ret;
	} else {
		/* B2: disable falhou, HW pode seguir carregando: manter
		 * bite armado (sem pet, corta charging) em vez de
		 * remover a unica protecao restante. */
		dev_err(chip->dev,
			"teardown: disable falhou (%d), bite mantido armado\n",
			ret);
	}
	chip->icl_apsd_ua = PMI632_ICL_SDP_UA;
	chip->usb_type = POWER_SUPPLY_USB_TYPE_UNKNOWN;
	ret = pmi632_apply_icl_locked(chip, chip->icl_apsd_ua,
				      chip->icl_user_cap_ua);
	if (ret && !first)
		first = ret;
	ret = pmi632_dpdm_set_locked(chip, false);
	if (ret && !first)
		first = ret;
	mutex_unlock(&chip->lock);
	return first;
}

static int pmi632_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct pmi632_charger *chip;
	struct power_supply_config usb_cfg = { };
	struct power_supply_config batt_cfg = { };
	static char *supplied_to[] = { "battery", "bms" };
	u32 reg;
	int ret, fcc_ua, fv_uv;

	chip = devm_kzalloc(dev, sizeof(*chip), GFP_KERNEL);
	if (!chip)
		return -ENOMEM;
	chip->dev = dev;
	mutex_init(&chip->lock);
	INIT_DELAYED_WORK(&chip->wdog_work, pmi632_wdog_work);
	INIT_DELAYED_WORK(&chip->apsd_work, pmi632_apsd_work);
	chip->usb_type = POWER_SUPPLY_USB_TYPE_UNKNOWN;
	chip->icl_user_cap_ua = PMI632_ICL_MAX_UA;
	chip->icl_apsd_ua = PMI632_ICL_SDP_UA;
	chip->icl_applied_ua = PMI632_ICL_SDP_UA;
	chip->fcc_cap_ua = PMI632_FCC_DEFAULT_UA;
	chip->fv_cap_uv = PMI632_FV_DEFAULT_UV;
	chip->fcc_ua = PMI632_FCC_DEFAULT_UA;
	chip->fv_uv = PMI632_FV_DEFAULT_UV;
	platform_set_drvdata(pdev, chip);

	/* Padrao dos filhos SPMI da ACK: regmap e do pai MFD. */
	chip->regmap = dev_get_regmap(dev->parent, NULL);
	if (!chip->regmap) {
		dev_err(dev, "sem regmap do pai (MFD qcom-spmi-pmic)\n");
		return -ENODEV;
	}
	/*
	 * Base validada como o QG valida a dele: sem reg ou base
	 * diferente de 0x1000, recusa sem escrever nada — escrever
	 * "disable" num periferico errado e pior que nao bindar.
	 * DTS atual: reg = <0x1000>.
	 */
	ret = of_property_read_u32(dev->of_node, "reg", &reg);
	if (ret || reg != PMI632_CHGR_BASE) {
		dev_err(dev, "reg invalido (%d, 0x%x), esperado 0x%x\n",
			ret, ret ? 0 : reg, PMI632_CHGR_BASE);
		return ret ? ret : -EINVAL;
	}
	chip->base = reg;

	/*
	 * Primeira escrita: charging OFF. O bootloader pode ter deixado
	 * charging ligado com limites dele; nada aqui religa ate o fim
	 * do probe (probed/ready so no fim, gate reavaliado la).
	 * Falha aqui nao aborta sozinha: clampa limites e segue — se o
	 * SPMI estiver morto, os passos seguintes falham e o teardown
	 * tenta desligar de novo; se for transiente, supervisiona.
	 */
	mutex_lock(&chip->lock);
	ret = pmi632_charging_set_locked(chip, false);
	if (ret)
		dev_err(dev,
			"disable inicial falhou (%d), clampando limites mesmo assim\n",
			ret);
	/* Bite-desabilita-charging desde ja, antes de qualquer defer. */
	ret = pmi632_wdog_config_locked(chip, true);
	if (ret)
		dev_err(dev, "config watchdog inicial falhou: %d\n", ret);
	ret = pmi632_apply_limits_locked(chip);
	mutex_unlock(&chip->lock);
	if (ret) {
		dev_err(dev, "falha ao clampar limites iniciais: %d\n", ret);
		goto err_teardown;
	}
	ret = pmi632_hw_init(chip);
	if (ret) {
		dev_err(dev, "hw_init falhou: %d\n", ret);
		goto err_teardown;
	}

	chip->dpdm_reg = devm_regulator_get_optional(dev, "dpdm");
	if (IS_ERR(chip->dpdm_reg)) {
		ret = PTR_ERR(chip->dpdm_reg);
		chip->dpdm_reg = NULL;
		if (ret == -EPROBE_DEFER)
			/*
			 * Defer com charging desligado, limites no
			 * piso e bite armado: estado seguro pra
			 * esperar o PHY. Teardown mantem isso.
			 */
			goto err_teardown;
		/* sem DPDM: segue sem */
	}

	usb_cfg.drv_data = chip;
	usb_cfg.of_node = dev->of_node;
	usb_cfg.supplied_to = supplied_to;
	usb_cfg.num_supplicants = ARRAY_SIZE(supplied_to);
	chip->usb_psy = devm_power_supply_register(dev, &pmi632_usb_desc,
						   &usb_cfg);
	if (IS_ERR(chip->usb_psy)) {
		ret = PTR_ERR(chip->usb_psy);
		goto err_teardown;
	}

	batt_cfg.drv_data = chip;
	batt_cfg.of_node = dev->of_node;
	chip->batt_psy = devm_power_supply_register(dev, &pmi632_batt_desc,
						    &batt_cfg);
	if (IS_ERR(chip->batt_psy)) {
		ret = PTR_ERR(chip->batt_psy);
		goto err_teardown;
	}

	/*
	 * Perfil do DT (so abaixa tetos; fix1: 500 mA/4,20 V) e limites.
	 * Sob lock: psy ja registrado, get_prop le os mesmos caches.
	 */
	mutex_lock(&chip->lock);
	pmi632_read_battery_info(chip);
	ret = pmi632_apply_limits_locked(chip);
	mutex_unlock(&chip->lock);
	if (ret)
		goto err_teardown;

	ret = pmi632_request_irqs(pdev, chip);
	if (ret)
		goto err_teardown;

	/*
	 * Fim do probe: classifica fonte se bootou plugado (piso ICL +
	 * APSD), arma supervisao e so entao o gate pode religar.
	 */
	mutex_lock(&chip->lock);
	chip->probed = true;
	chip->ready = chip->wdog_armed && chip->limits_applied;
	pmi632_plugin_handle_locked(chip);
	schedule_delayed_work(&chip->wdog_work,
			      msecs_to_jiffies(WDOG_PET_INTERVAL_MS));
	ret = chip->charging_enabled;
	fcc_ua = chip->fcc_ua;
	fv_uv = chip->fv_uv;
	mutex_unlock(&chip->lock);
	pmi632_notify(chip);

	dev_info(dev, "PMI632 SMB5: FCC=%d uA FV=%d uV ICL<=%d uA, BC1.2/5V, charging %s\n",
		 fcc_ua, fv_uv, PMI632_ICL_MAX_UA,
		 ret ? "ligado (gate limpo)" : "desligado (gate/ready)");
	return 0;

err_teardown:
	/* Erro de probe nunca deixa charging do bootloader ligado. */
	if (pmi632_teardown(chip))
		dev_err(dev, "teardown pos-erro tambem falhou no HW\n");
	return ret;
}

static int pmi632_remove(struct platform_device *pdev)
{
	struct pmi632_charger *chip = platform_get_drvdata(pdev);
	int ret = pmi632_teardown(chip);

	if (ret)
		dev_err(chip->dev, "remove: estado seguro nao confirmado: %d\n",
			ret);
	return ret;
}

/*
 * Suspend: charging OFF + wdog desarmado + dpdm off. Nao carrega
 * suspenso (decisao degrau 7: sem pet/gate rodando, nao carrega).
 * Falha ao desligar aborta o suspend — sistema acordado supervisiona.
 */
static int pmi632_suspend(struct device *dev)
{
	struct pmi632_charger *chip = dev_get_drvdata(dev);
	int ret;

	mutex_lock(&chip->lock);
	if (chip->dead) {
		mutex_unlock(&chip->lock);
		return 0;
	}
	chip->suspended = true;
	chip->ready = false;
	chip->apsd_pending = false;
	ret = pmi632_charging_set_locked(chip, false);
	if (ret)
		goto rollback;
	ret = pmi632_wdog_config_locked(chip, false);
	if (ret)
		goto rollback;
	pmi632_dpdm_set_locked(chip, false);
	mutex_unlock(&chip->lock);
	return 0;

rollback:
	chip->suspended = false;
	chip->ready = chip->wdog_armed && chip->limits_applied;
	pmi632_update_charging_locked(chip);
	mutex_unlock(&chip->lock);
	dev_err(dev, "suspend abortado, charging supervisionado: %d\n",
		ret);
	return ret;
}

/*
 * Resume: reaplica limites, rearma wdog, reclassifica a fonte do
 * piso e so religa pelo gate. Erro aqui nao trava o PM: charging
 * fica desligado e o wdog_work retenta config/limites/gate.
 */
static int pmi632_resume(struct device *dev)
{
	struct pmi632_charger *chip = dev_get_drvdata(dev);
	bool notify = false;
	int ret;

	mutex_lock(&chip->lock);
	if (chip->dead) {
		mutex_unlock(&chip->lock);
		return 0;
	}
	chip->suspended = false;
	ret = pmi632_apply_limits_locked(chip);
	if (ret)
		dev_err(dev, "resume: limites falharam: %d\n", ret);
	ret = pmi632_wdog_config_locked(chip, true);
	if (ret)
		dev_err(dev, "resume: watchdog falhou: %d\n", ret);
	chip->ready = chip->wdog_armed && chip->limits_applied;
	notify = pmi632_plugin_handle_locked(chip);
	mod_delayed_work(system_wq, &chip->wdog_work,
			 msecs_to_jiffies(WDOG_PET_INTERVAL_MS));
	mutex_unlock(&chip->lock);
	if (notify)
		pmi632_notify(chip);
	return 0;
}

static SIMPLE_DEV_PM_OPS(pmi632_pm_ops, pmi632_suspend, pmi632_resume);

/*
 * Shutdown: mesmo estado seguro do remove, sem disable_irq/cancel
 * (nao atrasar poweroff); dead impede handler/work de religar.
 */
static void pmi632_shutdown(struct platform_device *pdev)
{
	struct pmi632_charger *chip = platform_get_drvdata(pdev);

	if (!chip)
		return;
	mutex_lock(&chip->lock);
	chip->dead = true;
	chip->ready = false;
	chip->apsd_pending = false;
	if (!pmi632_charging_set_locked(chip, false))
		pmi632_wdog_config_locked(chip, false);
	else
		dev_err(chip->dev,
			"shutdown: disable falhou, bite mantido armado\n");
	pmi632_dpdm_set_locked(chip, false);
	mutex_unlock(&chip->lock);
}

static const struct of_device_id pmi632_of_match[] = {
	{ .compatible = "qcom,pmi632-charger" },
	{ }
};
MODULE_DEVICE_TABLE(of, pmi632_of_match);

static struct platform_driver pmi632_driver = {
	.driver = {
		.name = "qcom-pmi632-charger",
		.of_match_table = pmi632_of_match,
		.pm = &pmi632_pm_ops,
	},
	.probe = pmi632_probe,
	.remove = pmi632_remove,
	.shutdown = pmi632_shutdown,
};
module_platform_driver(pmi632_driver);

MODULE_DESCRIPTION("Qualcomm PMI632 SMB5 charger (degrau 7 A01)");
MODULE_LICENSE("GPL v2");
