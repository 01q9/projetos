// SPDX-License-Identifier: GPL-2.0-only
/*
 * qcom_pmi632_charger.c — esqueleto enxuto do charger SMB5 do PMI632
 * para o kernel 5.10 (ACK android13-5.10) do Galaxy A01 (SM-A015M).
 *
 * RASCUNHO do degrau 4, frente 04. NAO compilado na arvore comum,
 * NAO testado em hardware, NAO flashar sem a integracao completa
 * (DTS + MFD + perfil de bateria stock + teste vigiado com medidor).
 * Ver RELATORIO.md nesta pasta para decisoes, lacunas e TODOs.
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

/* BATIF */
#define BAT_TERMINAL_MISSING_RT_STS_BIT		BIT(5)
#define BAT_THERM_OR_ID_MISSING_RT_STS_BIT	BIT(4)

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
 * ilog2(64/16) = 2, shift 2), bite 8 s (BITE_WDOG_TIMEOUT_8S = 3),
 * bite NAO desabilita charging (bit7 = 0 na escrita mascarada).
 * Petamos a cada 16 s (bark/4) via delayed work + na IRQ de bark,
 * igual ao wdog_bark_irq_handler do downstream.
 */
#define WDOG_BARK_FIELD		(2 << 2)	/* 64 s */
#define WDOG_BITE_FIELD		3		/* 8 s */
#define WDOG_PET_INTERVAL_MS	16000
#define APSD_POLL_MS		500
#define APSD_POLL_RETRIES	10

struct pmi632_charger {
	struct device *dev;
	struct regmap *regmap;
	u32 base;			/* base do CHGR (0x1000) */
	struct mutex lock;		/* serializa escrita de limites */
	struct power_supply *usb_psy;
	struct power_supply *batt_psy;
	struct regulator *dpdm_reg;	/* opcional, pode ser NULL */
	bool dpdm_enabled;
	int fcc_ua;			/* ja clampado */
	int fv_uv;			/* ja clampado */
	int fcc_cap_ua;			/* teto do perfil DT (pre-identidade 500mA) */
	int fv_cap_uv;			/* teto do perfil DT (pre-identidade 4,20V) */
	int icl_user_cap_ua;		/* teto via psy, clampado */
	int icl_apsd_ua;		/* teto pelo tipo BC1.2 */
	int icl_applied_ua;		/* o que foi escrito no HW */
	enum power_supply_usb_type usb_type;
	int apsd_retries;
	struct delayed_work wdog_work;
	struct delayed_work apsd_work;
};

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

/* Chamado com chip->lock tomado. */
static int pmi632_apply_icl_locked(struct pmi632_charger *chip)
{
	int icl = min(chip->icl_apsd_ua, chip->icl_user_cap_ua);
	int ret;

	icl = pmi632_clamp_icl(chip, icl);
	ret = pmi632_set_param(chip, USBIN_CURRENT_LIMIT_CFG,
			       ICL_MIN_UA, ICL_STEP_UA, icl);
	if (!ret)
		chip->icl_applied_ua = icl;
	return ret;
}

static int pmi632_apply_limits_locked(struct pmi632_charger *chip)
{
	int ret;

	ret = pmi632_set_param(chip, CHGR_FAST_CHARGE_CURRENT_CFG,
			       FCC_MIN_UA, FCC_STEP_UA, chip->fcc_ua);
	if (ret)
		return ret;
	ret = pmi632_set_param(chip, CHGR_FLOAT_VOLTAGE_CFG,
			       FV_MIN_UV, FV_STEP_UV, chip->fv_uv);
	if (ret)
		return ret;
	return pmi632_apply_icl_locked(chip);
}

/* ------------------------------------------------------------------ */
/* Watchdog: pet periodico + pet na IRQ de bark                       */
/* ------------------------------------------------------------------ */
static int pmi632_wdog_pet(struct pmi632_charger *chip)
{
	return pmi632_write(chip, BARK_BITE_WDOG_PET,
			    BARK_BITE_WDOG_PET_BIT);
}

static void pmi632_wdog_work(struct work_struct *work)
{
	struct pmi632_charger *chip = container_of(to_delayed_work(work),
					struct pmi632_charger, wdog_work);

	/*
	 * O timer so arma no plugin (WDOG_TIMER_EN_ON_PLUGIN), entao
	 * sem cabo nao ha o que petar. Com cabo, petar sempre: se o
	 * bark disparar, a IRQ peta de novo e o bite (8 s) nao chega.
	 * TODO(degrau4): comportamento em suspend — delayed work nao
	 * roda suspenso; dependemos da IRQ de bark como wake. Confirmar
	 * que usbin-plugin/wdog-bark acordam o SoC no DTS final.
	 */
	if (pmi632_usb_present(chip)) {
		int ret = pmi632_wdog_pet(chip);

		if (ret)
			dev_warn(chip->dev, "pet do watchdog falhou: %d\n",
				 ret);
	}
	schedule_delayed_work(&chip->wdog_work,
			      msecs_to_jiffies(WDOG_PET_INTERVAL_MS));
}

static int pmi632_wdog_config(struct pmi632_charger *chip)
{
	int ret;

	/* Bark 64 s, bite 8 s, bite sem desabilitar charging. */
	ret = pmi632_update(chip, SNARL_BARK_BITE_WD_CFG,
			    BITE_WDOG_DISABLE_CHARGING_CFG_BIT |
			    BARK_WDOG_TIMEOUT_MASK | BITE_WDOG_TIMEOUT_MASK,
			    WDOG_BARK_FIELD | WDOG_BITE_FIELD);
	if (ret)
		return ret;

	/* Igual ao smblib_configure_wdog(enable=true) do downstream. */
	return pmi632_update(chip, WD_CFG,
			     WATCHDOG_TRIGGER_AFP_EN_BIT |
			     WDOG_TIMER_EN_ON_PLUGIN_BIT |
			     BARK_WDOG_INT_EN_BIT,
			     WDOG_TIMER_EN_ON_PLUGIN_BIT |
			     BARK_WDOG_INT_EN_BIT);
}

/* ------------------------------------------------------------------ */
/* APSD / BC1.2                                                       */
/* ------------------------------------------------------------------ */
/*
 * Mapa APSD -> ICL, conservador. O downstream usa DCP 1,8–2,0 A e
 * CDP 1,5 A (smb5-lib.h, hacks HS70) — aqui tudo clampado a 1,0 A.
 * Float e desconhecido ficam em 500 mA (downstream forca 500 mA no
 * desconhecido e trata float como 500 mA). Bits QC sao tratados
 * como DCP comum: HVDCP esta desligado, a tensao fica em 5 V.
 */
static void pmi632_apsd_apply(struct pmi632_charger *chip)
{
	u8 apsd_stat, result;
	int icl = PMI632_ICL_SDP_UA;
	enum power_supply_usb_type type = POWER_SUPPLY_USB_TYPE_UNKNOWN;

	if (!pmi632_usb_present(chip)) {
		type = POWER_SUPPLY_USB_TYPE_UNKNOWN;
		goto apply;
	}
	if (pmi632_read(chip, APSD_STATUS, &apsd_stat) ||
	    pmi632_read(chip, APSD_RESULT_STATUS, &result))
		goto apply;
	if (!(apsd_stat & APSD_DTC_STATUS_DONE_BIT))
		goto apply;	/* ainda detectando: fica em 500 mA */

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

apply:
	mutex_lock(&chip->lock);
	chip->usb_type = type;
	chip->icl_apsd_ua = icl;
	pmi632_apply_icl_locked(chip);
	mutex_unlock(&chip->lock);
	dev_info(chip->dev, "APSD: tipo=%d ICL=%d uA\n", type,
		 chip->icl_applied_ua);
	if (chip->usb_psy)
		power_supply_changed(chip->usb_psy);
	if (chip->batt_psy)
		power_supply_changed(chip->batt_psy);
}

static void pmi632_apsd_work(struct work_struct *work)
{
	struct pmi632_charger *chip = container_of(to_delayed_work(work),
					struct pmi632_charger, apsd_work);
	u8 apsd_stat;

	/*
	 * Poll curto apos o plugin/src-change ate o APSD terminar.
	 * TODO(degrau4): confirmar se usbin-src-change sozinho basta
	 * (downstream trata APSD-done por ele) e aposentar o poll.
	 */
	if (pmi632_usb_present(chip) &&
	    !pmi632_read(chip, APSD_STATUS, &apsd_stat) &&
	    !(apsd_stat & APSD_DTC_STATUS_DONE_BIT) &&
	    chip->apsd_retries < APSD_POLL_RETRIES) {
		chip->apsd_retries++;
		schedule_delayed_work(&chip->apsd_work,
				      msecs_to_jiffies(APSD_POLL_MS));
		return;
	}
	chip->apsd_retries = 0;
	pmi632_apsd_apply(chip);
}

static int pmi632_dpdm_enable(struct pmi632_charger *chip, bool enable)
{
	int ret = 0;

	/*
	 * DPDM e o regulador do PHY USB (downstream: dpdm-supply =
	 * <&qusb_phy>) que alimenta D+/D- para o APSD. Opcional aqui:
	 * sem ele no DT, assumimos que o PHY ja esta alimentado.
	 * TODO(degrau4): amarrar com a frente USB/PHY e confirmar se
	 * precisa ficar ligado so durante a deteccao.
	 */
	if (!chip->dpdm_reg || chip->dpdm_enabled == enable)
		return 0;
	if (enable)
		ret = regulator_enable(chip->dpdm_reg);
	else
		ret = regulator_disable(chip->dpdm_reg);
	if (!ret)
		chip->dpdm_enabled = enable;
	return ret;
}

static void pmi632_plugin_handle(struct pmi632_charger *chip)
{
	if (pmi632_usb_present(chip)) {
		/* Volta ao piso seguro ate o APSD reclassificar. */
		mutex_lock(&chip->lock);
		chip->icl_apsd_ua = PMI632_ICL_SDP_UA;
		pmi632_apply_icl_locked(chip);
		mutex_unlock(&chip->lock);

		pmi632_dpdm_enable(chip, true);
		/* Re-roda o APSD (downstream: smblib_rerun_apsd). */
		pmi632_update(chip, CMD_APSD, APSD_RERUN_BIT,
			      APSD_RERUN_BIT);
		chip->apsd_retries = 0;
		schedule_delayed_work(&chip->apsd_work,
				      msecs_to_jiffies(APSD_POLL_MS));
		pmi632_wdog_pet(chip);
	} else {
		cancel_delayed_work(&chip->apsd_work);
		pmi632_dpdm_enable(chip, false);
		mutex_lock(&chip->lock);
		chip->usb_type = POWER_SUPPLY_USB_TYPE_UNKNOWN;
		chip->icl_apsd_ua = PMI632_ICL_SDP_UA;
		pmi632_apply_icl_locked(chip);
		mutex_unlock(&chip->lock);
	}
	if (chip->usb_psy)
		power_supply_changed(chip->usb_psy);
	if (chip->batt_psy)
		power_supply_changed(chip->batt_psy);
}

/* ------------------------------------------------------------------ */
/* IRQs (nomes do downstream pmi632.dtsi)                             */
/* ------------------------------------------------------------------ */
static irqreturn_t pmi632_plugin_irq(int irq, void *data)
{
	pmi632_plugin_handle(data);
	return IRQ_HANDLED;
}

static irqreturn_t pmi632_src_change_irq(int irq, void *data)
{
	struct pmi632_charger *chip = data;

	chip->apsd_retries = 0;
	schedule_delayed_work(&chip->apsd_work, 0);
	return IRQ_HANDLED;
}

static irqreturn_t pmi632_wdog_bark_irq(int irq, void *data)
{
	struct pmi632_charger *chip = data;

	/* Igual ao downstream: bark = peta e segue. */
	if (pmi632_wdog_pet(chip))
		dev_warn(chip->dev, "pet na IRQ de bark falhou\n");
	return IRQ_HANDLED;
}

static irqreturn_t pmi632_changed_irq(int irq, void *data)
{
	struct pmi632_charger *chip = data;

	/*
	 * chg-state-change / usbin-ov / usbin-uv / bat-temp: so
	 * notifica. TODO(degrau4): workaround USBIN-OV (debounce) e
	 * weak-adapter do downstream; teto termico via bat-temp/ADC.
	 */
	if (chip->usb_psy)
		power_supply_changed(chip->usb_psy);
	if (chip->batt_psy)
		power_supply_changed(chip->batt_psy);
	return IRQ_HANDLED;
}

struct pmi632_irq {
	const char *name;
	irq_handler_t handler;
	bool required;
	bool wake;
};

static const struct pmi632_irq pmi632_irqs[] = {
	{ "usbin-plugin",	pmi632_plugin_irq,	true,	true },
	{ "wdog-bark",		pmi632_wdog_bark_irq,	true,	true },
	{ "usbin-src-change",	pmi632_src_change_irq,	false,	true },
	{ "chg-state-change",	pmi632_changed_irq,	false,	true },
	{ "usbin-ov",		pmi632_changed_irq,	false,	false },
	{ "usbin-uv",		pmi632_changed_irq,	false,	true },
	{ "bat-temp",		pmi632_changed_irq,	false,	true },
	/*
	 * TODO(degrau4): wdog-snarl (downstream nem handler poe),
	 * aicl-done/aicl-fail, usbin-icl-change, bat-ov/bat-low/
	 * bat-terminal-missing, typec-or-rid-detect-change (micro-USB
	 * state/moisture). Entram quando houver consumidor real.
	 */
};

static int pmi632_request_irqs(struct platform_device *pdev,
			       struct pmi632_charger *chip)
{
	unsigned int i;
	int irq, ret;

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
		if (pmi632_irqs[i].wake)
			enable_irq_wake(irq);	/* erro nao e fatal */
	}
	return 0;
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
	int ret;

	switch (psp) {
	case POWER_SUPPLY_PROP_PRESENT:
		val->intval = pmi632_usb_present(chip);
		return 0;
	case POWER_SUPPLY_PROP_ONLINE:
		/* Downstream: USE_USBIN + fonte valida. */
		ret = pmi632_read(chip, POWER_PATH_STATUS, &stat);
		if (ret)
			return ret;
		val->intval = !!(stat & USE_USBIN_BIT) &&
			      !!(stat & VALID_INPUT_POWER_SOURCE_BIT);
		return 0;
	case POWER_SUPPLY_PROP_USB_TYPE:
		val->intval = chip->usb_type;
		return 0;
	case POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT:
		val->intval = chip->icl_applied_ua;
		return 0;
	case POWER_SUPPLY_PROP_CURRENT_MAX:
		/* ICL assentado no DCDC (downstream: icl_stat). */
		return pmi632_get_param(chip, ICL_STATUS,
					ICL_MIN_UA, ICL_STEP_UA,
					&val->intval);
	default:
		return -EINVAL;
	}
}

static int pmi632_usb_set_prop(struct power_supply *psy,
			       enum power_supply_property psp,
			       const union power_supply_propval *val)
{
	struct pmi632_charger *chip = power_supply_get_drvdata(psy);
	int ret;

	if (psp != POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT)
		return -EINVAL;
	mutex_lock(&chip->lock);
	chip->icl_user_cap_ua = pmi632_clamp_icl(chip, val->intval);
	ret = pmi632_apply_icl_locked(chip);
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

static int pmi632_batt_get_prop(struct power_supply *psy,
				enum power_supply_property psp,
				union power_supply_propval *val)
{
	struct pmi632_charger *chip = power_supply_get_drvdata(psy);
	u8 stat;
	int ret;

	switch (psp) {
	case POWER_SUPPLY_PROP_PRESENT:
		ret = pmi632_read(chip, BATIF_OFF + INT_RT_STS_OFF, &stat);
		if (ret)
			return ret;
		val->intval = !(stat & (BAT_THERM_OR_ID_MISSING_RT_STS_BIT |
					BAT_TERMINAL_MISSING_RT_STS_BIT));
		return 0;
	case POWER_SUPPLY_PROP_STATUS:
		return pmi632_batt_status(chip, &val->intval);
	case POWER_SUPPLY_PROP_HEALTH:
		ret = pmi632_read(chip, BATTERY_CHARGER_STATUS_2, &stat);
		if (ret)
			return ret;
		val->intval = (stat & CHARGER_ERROR_BAT_OV_BIT) ?
			POWER_SUPPLY_HEALTH_OVERVOLTAGE :
			POWER_SUPPLY_HEALTH_GOOD;
		return 0;
	case POWER_SUPPLY_PROP_CHARGE_TYPE:
		ret = pmi632_read(chip, BATTERY_CHARGER_STATUS_1, &stat);
		if (ret)
			return ret;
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
		return 0;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT:
		val->intval = chip->fcc_ua;
		return 0;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT_MAX:
		val->intval = min(chip->fcc_cap_ua, PMI632_FCC_MAX_UA);
		return 0;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE:
		val->intval = chip->fv_uv;
		return 0;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE_MAX:
		val->intval = min(chip->fv_cap_uv, PMI632_FV_MAX_UV);
		return 0;
	default:
		return -EINVAL;
	}
}

static int pmi632_batt_set_prop(struct power_supply *psy,
				enum power_supply_property psp,
				const union power_supply_propval *val)
{
	struct pmi632_charger *chip = power_supply_get_drvdata(psy);
	int ret = 0;

	mutex_lock(&chip->lock);
	switch (psp) {
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT:
		chip->fcc_ua = pmi632_clamp_fcc(chip, val->intval);
		ret = pmi632_set_param(chip, CHGR_FAST_CHARGE_CURRENT_CFG,
				       FCC_MIN_UA, FCC_STEP_UA, chip->fcc_ua);
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE:
		chip->fv_uv = pmi632_clamp_fv(chip, val->intval);
		ret = pmi632_set_param(chip, CHGR_FLOAT_VOLTAGE_CFG,
				       FV_MIN_UV, FV_STEP_UV, chip->fv_uv);
		break;
	default:
		ret = -EINVAL;
		break;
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

	ret = pmi632_wdog_config(chip);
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
	if (info.constant_charge_current_max_ua > 0)
		chip->fcc_cap_ua = min(info.constant_charge_current_max_ua,
				       PMI632_FCC_MAX_UA);
	if (info.constant_charge_voltage_max_uv > 0)
		chip->fv_cap_uv = min(info.constant_charge_voltage_max_uv,
				      PMI632_FV_MAX_UV);
	chip->fcc_ua = pmi632_clamp_fcc(chip, chip->fcc_cap_ua);
	chip->fv_uv = pmi632_clamp_fv(chip, chip->fv_cap_uv);
	dev_info(chip->dev, "perfil DT: FCC=%d uA FV=%d uV (clampados)\n",
		 chip->fcc_ua, chip->fv_uv);
}

/* ------------------------------------------------------------------ */
/* Probe / remove / PM                                                */
/* ------------------------------------------------------------------ */
static int pmi632_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct pmi632_charger *chip;
	struct power_supply_config usb_cfg = { };
	struct power_supply_config batt_cfg = { };
	static char *supplied_to[] = { "battery" };
	u32 reg;
	int ret;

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
	platform_set_drvdata(pdev, chip);

	/* Padrao dos filhos SPMI da ACK: regmap e do pai MFD. */
	chip->regmap = dev_get_regmap(dev->parent, NULL);
	if (!chip->regmap) {
		dev_err(dev, "sem regmap do pai (MFD qcom-spmi-pmic)\n");
		return -ENODEV;
	}
	ret = of_property_read_u32(dev->of_node, "reg", &reg);
	if (ret) {
		/*
		 * TODO(degrau4/DTS): reg = <0x1000 0x700> no no do
		 * charger. Sem reg, assume a base downstream do CHGR
		 * para o rascunho nao depender da frente de DTS.
		 */
		dev_warn(dev, "sem reg no DT, assumindo base 0x1000\n");
		reg = 0x1000;
	}
	chip->base = reg;

	chip->dpdm_reg = devm_regulator_get_optional(dev, "dpdm");
	if (IS_ERR(chip->dpdm_reg)) {
		ret = PTR_ERR(chip->dpdm_reg);
		if (ret == -EPROBE_DEFER)
			return ret;
		chip->dpdm_reg = NULL;	/* sem DPDM: segue sem */
	}

	/*
	 * Ordem segura: primeiro clampa o que o bootloader deixou
	 * (FCC/ICL no piso, HVDCP off), so depois registra psy,
	 * le perfil, programa limites finais e habilita charging.
	 */
	chip->fcc_cap_ua = PMI632_FCC_DEFAULT_UA;
	chip->fv_cap_uv = PMI632_FV_DEFAULT_UV;
	chip->fcc_ua = PMI632_FCC_DEFAULT_UA;
	chip->fv_uv = PMI632_FV_DEFAULT_UV;
	mutex_lock(&chip->lock);
	ret = pmi632_apply_limits_locked(chip);
	mutex_unlock(&chip->lock);
	if (ret) {
		dev_err(dev, "falha ao clampar limites iniciais: %d\n", ret);
		return ret;
	}
	ret = pmi632_hw_init(chip);
	if (ret) {
		dev_err(dev, "hw_init falhou: %d\n", ret);
		return ret;
	}

	usb_cfg.drv_data = chip;
	usb_cfg.of_node = dev->of_node;
	usb_cfg.supplied_to = supplied_to;
	usb_cfg.num_supplicants = ARRAY_SIZE(supplied_to);
	chip->usb_psy = devm_power_supply_register(dev, &pmi632_usb_desc,
						   &usb_cfg);
	if (IS_ERR(chip->usb_psy))
		return PTR_ERR(chip->usb_psy);

	batt_cfg.drv_data = chip;
	batt_cfg.of_node = dev->of_node;
	chip->batt_psy = devm_power_supply_register(dev, &pmi632_batt_desc,
						    &batt_cfg);
	if (IS_ERR(chip->batt_psy))
		return PTR_ERR(chip->batt_psy);

	/* Perfil do DT (so abaixa tetos) e limites finais. */
	pmi632_read_battery_info(chip);
	mutex_lock(&chip->lock);
	ret = pmi632_apply_limits_locked(chip);
	mutex_unlock(&chip->lock);
	if (ret)
		return ret;

	ret = pmi632_request_irqs(pdev, chip);
	if (ret)
		return ret;

	/* Habilita charging so com limites ja programados. */
	ret = pmi632_update(chip, CHARGING_ENABLE_CMD,
			    CHARGING_ENABLE_CMD_BIT,
			    CHARGING_ENABLE_CMD_BIT);
	if (ret)
		return ret;

	/* Se bootou plugado, classifica a fonte ja no probe. */
	pmi632_plugin_handle(chip);
	schedule_delayed_work(&chip->wdog_work,
			      msecs_to_jiffies(WDOG_PET_INTERVAL_MS));

	dev_info(dev, "PMI632 SMB5: FCC=%d uA FV=%d uV ICL<=%d uA, BC1.2/5V\n",
		 chip->fcc_ua, chip->fv_uv, PMI632_ICL_MAX_UA);
	return 0;
}

static int pmi632_remove(struct platform_device *pdev)
{
	struct pmi632_charger *chip = platform_get_drvdata(pdev);

	cancel_delayed_work_sync(&chip->wdog_work);
	cancel_delayed_work_sync(&chip->apsd_work);
	/*
	 * Rascunho conservador: desliga charging e volta o ICL ao
	 * piso ao sair, para nao deixar o HW com limite nosso sem
	 * ninguem petando o watchdog. TODO(degrau4): decidir se o
	 * comportamento final e este ou entregar de volta ao
	 * estado do bootloader (APSD forcado, como no downstream).
	 */
	pmi632_update(chip, CHARGING_ENABLE_CMD,
		      CHARGING_ENABLE_CMD_BIT, 0);
	mutex_lock(&chip->lock);
	chip->icl_apsd_ua = PMI632_ICL_SDP_UA;
	pmi632_apply_icl_locked(chip);
	mutex_unlock(&chip->lock);
	pmi632_dpdm_enable(chip, false);
	return 0;
}

static int pmi632_resume(struct device *dev)
{
	struct pmi632_charger *chip = dev_get_drvdata(dev);
	int ret;

	/* Reafirma limites e pet apos suspend (estado pode ter mudado). */
	mutex_lock(&chip->lock);
	ret = pmi632_apply_limits_locked(chip);
	mutex_unlock(&chip->lock);
	if (!ret)
		pmi632_plugin_handle(chip);
	return ret;
}

static SIMPLE_DEV_PM_OPS(pmi632_pm_ops, NULL, pmi632_resume);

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
};
module_platform_driver(pmi632_driver);

MODULE_DESCRIPTION("Qualcomm PMI632 SMB5 charger (degrau 4 A01)");
MODULE_LICENSE("GPL v2");
