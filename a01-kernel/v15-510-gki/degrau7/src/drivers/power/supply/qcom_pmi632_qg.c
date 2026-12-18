// SPDX-License-Identifier: GPL-2.0
/*
 * Rascunho degrau 4 / frente 6: QGauge do PMI632, read-only, espírito 5.10.
 *
 * NÃO é o qcom_qg upstream (série nov/2026) nem transplante do downstream
 * 4.9: é um esqueleto pra validar registradores no bring-up do A01 antes
 * do charger SMB5 existir. Ver RELATORIO.md ao lado pra fontes e TODOs.
 *
 * Registradores/escalas: downstream qpnp-qg (qg-reg.h, qg-defs.h,
 * qg-util.c). SOC é derivado de OCV (sem coulomb counting, igual ao
 * upstream); status é derivado de power_supply_am_i_supplied() e mente
 * descarregando plugado — limitação conhecida, não bug escondido.
 *
 * Nada aqui escreve em registrador de configuração nem em SDAM. As únicas
 * escritas são as que o próprio downstream faz pra ler: hold do burst-avg
 * (DATA_CTL2) e limpar o STATUS2 sticky após a leitura.
 *
 * Degrau 7: todas as leituras sob mutex (hold/sticky/info não rasgam
 * entre get_property concorrentes), sticky só limpa depois da leitura
 * do OCV confirmar, hold preso é retentado, SDAM/IIO defer propagam,
 * remove marca dead antes de soltar o battery-info.
 */

#include <linux/bitfield.h>
#include <linux/iio/consumer.h>
#include <linux/limits.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/nvmem-consumer.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/power_supply.h>
#include <linux/regmap.h>
#include <linux/slab.h>

/* qg-reg.h (downstream) */
#define QG_PERPH_TYPE_REG		0x04
#define QG_TYPE				0x0d

#define QG_STATUS1_REG			0x08
#define QG_OK_BIT			BIT(7)
#define QG_BATTERY_PRESENT_BIT		BIT(0)

#define QG_STATUS2_REG			0x09	/* sticky: ler limpa (write 0) */
#define QG_GOOD_OCV_BIT			BIT(1)

#define QG_DATA_CTL2_REG		0x42
#define QG_BURST_AVG_HOLD_BIT		BIT(0)

#define QG_S7_PON_OCV_V_DATA0_REG	0x70
#define QG_S3_GOOD_OCV_V_DATA0_REG	0x74
#define QG_LAST_ADC_V_DATA0_REG		0xc0
#define QG_LAST_BURST_AVG_I_DATA0_REG	0xc6

/* qg-defs.h (downstream): escalas confirmadas, não mexer sem fonte */
#define QG_V_RAW_TO_UV(raw)	div_u64(194637ULL * (u64)(raw), 1000)
#define QG_I_RAW_TO_UA(raw)	div_s64(152588LL * (s64)(raw), 1000)

#define PMI632_QG_BASE		0x4800

struct pmi632_qg {
	struct device *dev;
	struct regmap *regmap;	/* do pai SPMI, como no downstream */
	u32 base;		/* 0x4800 no PMI632 (validado no probe) */
	struct mutex lock;	/* serializa hold/sticky/info/dead */
	bool dead;
	bool hold_stuck;	/* clear do burst-avg hold falhou */
	struct power_supply *psy;
	struct power_supply_battery_info *info; /* monitored-battery, pode faltar */
	struct iio_channel *bat_therm;		/* opcional; ver RELATORIO §5 */
	/* SDAM via NVMEM, só leitura. TODO: nomes das cells são proposta
	 * local; alinhar com o binding do qcom_qg upstream antes do DTS. */
	struct nvmem_cell *sdam_valid;
	struct nvmem_cell *sdam_soc;
	struct nvmem_cell *sdam_ocv;
};

/* Palavra de dados do QG: 2 bytes little-endian (qg_read_raw_data). */
static int qg_read16(struct pmi632_qg *qg, u32 offset, u16 *val)
{
	u8 buf[2];
	int rc;

	rc = regmap_bulk_read(qg->regmap, qg->base + offset, buf, sizeof(buf));
	if (rc)
		return rc;
	*val = buf[0] | (buf[1] << 8);
	return 0;
}

static int qg_read_status1(struct pmi632_qg *qg, u32 *status)
{
	return regmap_read(qg->regmap, qg->base + QG_STATUS1_REG, status);
}

/* Direta: STATUS1.BATTERY_PRESENT (is_battery_present downstream). */
static int qg_present(struct pmi632_qg *qg, int *present)
{
	u32 status;
	int rc = qg_read_status1(qg, &status);

	if (rc)
		return rc;
	*present = !!(status & QG_BATTERY_PRESENT_BIT);
	return 0;
}

/*
 * Direta: LAST_ADC_V (qg_get_battery_voltage downstream).
 * Downstream finge 3,7 V sem bateria; aqui -ENODATA, quem lê decide.
 */
static int qg_voltage_now(struct pmi632_qg *qg, int *uv)
{
	int present, rc;
	u16 raw;

	rc = qg_present(qg, &present);
	if (rc)
		return rc;
	if (!present)
		return -ENODATA;
	rc = qg_read16(qg, QG_LAST_ADC_V_DATA0_REG, &raw);
	if (rc)
		return rc;
	*uv = QG_V_RAW_TO_UV(raw);
	return 0;
}

/*
 * Direta: LAST_BURST_AVG_I com hold (qg_get_battery_current downstream).
 *
 * TODO sinal: downstream entrega carregando = negativo (fg-alg.c nega
 * pra TTF; ESR_CHG_MIN_IBAT_UA = -450000). Mantido o sinal cru aqui;
 * confirmar a convenção esperada (health HAL / qcom_qg upstream) antes
 * de integrar. Não inverter no chute.
 */
static int qg_current_now(struct pmi632_qg *qg, int *ua)
{
	int present, rc, rc2;
	u16 raw;

	rc = qg_present(qg, &present);
	if (rc)
		return rc;
	if (!present)
		return -ENODATA;

	/*
	 * Hold preso de leitura anterior (clear falhou): tenta soltar
	 * antes de segurar de novo, senão CURRENT_NOW congela pra
	 * sempre num valor velho sem ninguém saber.
	 */
	if (qg->hold_stuck) {
		rc = regmap_update_bits(qg->regmap,
					qg->base + QG_DATA_CTL2_REG,
					QG_BURST_AVG_HOLD_BIT, 0);
		if (rc)
			return rc;
		qg->hold_stuck = false;
	}

	rc = regmap_update_bits(qg->regmap, qg->base + QG_DATA_CTL2_REG,
				QG_BURST_AVG_HOLD_BIT, QG_BURST_AVG_HOLD_BIT);
	if (rc)
		return rc;
	rc = qg_read16(qg, QG_LAST_BURST_AVG_I_DATA0_REG, &raw);
	rc2 = regmap_update_bits(qg->regmap, qg->base + QG_DATA_CTL2_REG,
				 QG_BURST_AVG_HOLD_BIT, 0);
	if (rc2) {
		qg->hold_stuck = true;
		dev_warn(qg->dev, "clear do hold burst-avg falhou: %d\n",
			 rc2);
		if (!rc)
			return rc2;
	}
	if (rc)
		return rc;

	*ua = QG_I_RAW_TO_UA(sign_extend32(raw, 15));
	return 0;
}

/*
 * Direta com validade parcial: S3_GOOD_OCV se GOOD_OCV, senão S7_PON_OCV
 * (qg_read_ocv downstream). STATUS2 é sticky: downstream escreve 0 pra
 * limpar após ler (qg-util.c is_sticky_register) — efeito colateral
 * herdado, coordenar se outro driver (charger/BCL) também ler.
 * Sem GOOD_OCV o OCV de PON pode estar velho; upstream admite -ENODATA
 * em voltage_ocv. TODO: decidir se PON velho vale ou vira -ENODATA.
 */
static int qg_voltage_ocv(struct pmi632_qg *qg, int *uv)
{
	int present;
	u32 status2;
	u16 raw;
	int rc;

	rc = qg_present(qg, &present);
	if (rc)
		return rc;
	if (!present)
		return -ENODATA;

	rc = regmap_read(qg->regmap, qg->base + QG_STATUS2_REG, &status2);
	if (rc)
		return rc;

	if (status2 & QG_GOOD_OCV_BIT)
		rc = qg_read16(qg, QG_S3_GOOD_OCV_V_DATA0_REG, &raw);
	else
		rc = qg_read16(qg, QG_S7_PON_OCV_V_DATA0_REG, &raw);
	if (rc)
		/*
		 * Não limpa o sticky: GOOD_OCV continua valendo pra
		 * próxima leitura em vez de cair pro PON velho.
		 * (Mutex garante que nenhum outro leitor limpa no meio;
		 * bit novo que o HW setar entre read e clear ainda pode
		 * ser limpo pelo write 0 — semântica do downstream.)
		 */
		return rc;
	if (!raw)
		return -ENODATA;

	rc = regmap_write(qg->regmap, qg->base + QG_STATUS2_REG, 0);
	if (rc)
		/* Dado válido; sticky preso só repete o mesmo OCV. */
		dev_warn(qg->dev, "clear STATUS2 sticky falhou: %d\n", rc);
	*uv = QG_V_RAW_TO_UV(raw);
	return 0;
}

/*
 * Direta via outro bloco: NTC no ADC5 (downstream VADC_BAT_THERM_PU1
 * 0x2a, deci°C). No 5.10 falta a entrada bat_therm em adc5_chans_pmic[]
 * e a scale function não foi confirmada (RELATORIO §5), então o canal
 * é opcional e sem ele é -ENODATA — downstream finge 250 deci°C sem
 * bateria, não copiado.
 * IIO_TEMP processed sai em mili°C; psy TEMP é deci°C.
 */
static int qg_temp(struct pmi632_qg *qg, int *decic)
{
	int millic, rc;

	if (!qg->bat_therm)
		return -ENODATA;
	rc = iio_read_channel_processed(qg->bat_therm, &millic);
	if (rc)
		return rc;
	*decic = millic / 100;
	return 0;
}

/*
 * SDAM só leitura (fallback/log). Encoding downstream: VALID=1,
 * SOC em %, OCV em µV (RELATORIO §6). Nunca escrever nesta fase: o
 * estado é do downstream/PBS e o stock espera ele intacto ao voltar.
 * TODO: endianness do nvmem_cell_read_u32 sobre qcom-spmi-sdam.
 */
static int qg_sdam_soc(struct pmi632_qg *qg, int *soc)
{
	u32 valid, val;
	int rc;

	if (!qg->sdam_valid || !qg->sdam_soc)
		return -ENODATA;
	rc = nvmem_cell_read_u32(qg->dev, "valid", &valid);
	if (rc || valid != 1)
		return rc ? rc : -ENODATA;
	rc = nvmem_cell_read_u32(qg->dev, "soc", &val);
	if (rc)
		return rc;
	if (val > 100)
		return -ENODATA;
	*soc = val;
	return 0;
}

/*
 * Derivada: OCV -> % pela tabela do monitored-battery
 * (power_supply_batinfo_ocv2cap, existe no 5.10). Sem coulomb counting,
 * igual ao qcom_qg upstream. Sem tabela (perfil Samsung do DTBO stock
 * ainda não extraído) cai pro SOC do SDAM rotulado, senão -ENODATA.
 * Nunca inventar tabela nem %.
 */
static int qg_capacity(struct pmi632_qg *qg, int *soc)
{
	int ocv_uv, decic, temp_c, present, rc;

	rc = qg_present(qg, &present);
	if (rc)
		return rc;
	if (!present)
		return -ENODATA;

	rc = qg_voltage_ocv(qg, &ocv_uv);
	if (!rc && qg->info) {
		/* TODO: sem temp, 25 °C é convenção, não medição. */
		temp_c = qg_temp(qg, &decic) ? 25 : decic / 10;
		rc = power_supply_batinfo_ocv2cap(qg->info, ocv_uv, temp_c);
		if (rc >= 0) {
			*soc = clamp(rc, 0, 100);
			return 0;
		}
	}
	return qg_sdam_soc(qg, soc);
}

/*
 * Derivada fraca: am_i_supplied (limitação declarada do upstream:
 * CHARGING com USB plugado mesmo descarregando). FULL/NOT_CHARGING
 * exigem o charger SMB5 — TODO quando ele entrar, status/health
 * downstream são dele, não do QG.
 */
static int qg_status(struct pmi632_qg *qg, int *status)
{
	int present, rc;

	rc = qg_present(qg, &present);
	if (rc)
		return rc;
	if (!present) {
		*status = POWER_SUPPLY_STATUS_UNKNOWN;
		return 0;
	}
	rc = power_supply_am_i_supplied(qg->psy);
	if (rc == -ENODEV) {
		/* Charger ainda não bindou/foi removido: sem supplier. */
		*status = POWER_SUPPLY_STATUS_UNKNOWN;
		return 0;
	}
	if (rc < 0)
		return rc;
	*status = rc ? POWER_SUPPLY_STATUS_CHARGING
		     : POWER_SUPPLY_STATUS_DISCHARGING;
	return 0;
}

/*
 * Derivada: presente + QG_OK = GOOD; temp fora da faixa do battery-info
 * = COLD/OVERHEAT. Sem temp, GOOD é só "presente e gauge OK", não
 * diagnóstico. Health de verdade (OV/OC/timers) é do charger.
 */
static int qg_health(struct pmi632_qg *qg, int *health)
{
	u32 status1;
	int decic, rc;

	rc = qg_read_status1(qg, &status1);
	if (rc)
		return rc;
	if (!(status1 & QG_BATTERY_PRESENT_BIT) || !(status1 & QG_OK_BIT)) {
		*health = POWER_SUPPLY_HEALTH_UNKNOWN;
		return 0;
	}
	if (qg->info && !qg_temp(qg, &decic)) {
		/* temp_min/max ausentes no DT viram INT_MIN/INT_MAX. */
		if (qg->info->temp_max != INT_MAX &&
		    decic / 10 > qg->info->temp_max) {
			*health = POWER_SUPPLY_HEALTH_OVERHEAT;
			return 0;
		}
		if (qg->info->temp_min != INT_MIN &&
		    decic / 10 < qg->info->temp_min) {
			*health = POWER_SUPPLY_HEALTH_COLD;
			return 0;
		}
	}
	*health = POWER_SUPPLY_HEALTH_GOOD;
	return 0;
}

static int qg_get_property(struct power_supply *psy,
			   enum power_supply_property psp,
			   union power_supply_propval *val)
{
	struct pmi632_qg *qg = power_supply_get_drvdata(psy);
	int rc;

	/*
	 * Mutex em tudo: hold do current, clear sticky do OCV, info e
	 * dead do remove não podem intercalar entre leitores. Ordem de
	 * lock QG -> charger (am_i_supplied chama ONLINE do charger);
	 * o charger nunca chama o QG, sem inversão.
	 */
	mutex_lock(&qg->lock);
	if (qg->dead) {
		mutex_unlock(&qg->lock);
		return -ENODEV;
	}
	switch (psp) {
	case POWER_SUPPLY_PROP_PRESENT:
		rc = qg_present(qg, &val->intval);
		break;
	case POWER_SUPPLY_PROP_VOLTAGE_NOW:
		rc = qg_voltage_now(qg, &val->intval);
		break;
	case POWER_SUPPLY_PROP_CURRENT_NOW:
		rc = qg_current_now(qg, &val->intval);
		break;
	case POWER_SUPPLY_PROP_VOLTAGE_OCV:
		rc = qg_voltage_ocv(qg, &val->intval);
		break;
	case POWER_SUPPLY_PROP_CAPACITY:
		rc = qg_capacity(qg, &val->intval);
		break;
	case POWER_SUPPLY_PROP_TEMP:
		rc = qg_temp(qg, &val->intval);
		break;
	case POWER_SUPPLY_PROP_STATUS:
		rc = qg_status(qg, &val->intval);
		break;
	case POWER_SUPPLY_PROP_HEALTH:
		rc = qg_health(qg, &val->intval);
		break;
	default:
		rc = -EINVAL;
		break;
	}
	mutex_unlock(&qg->lock);
	return rc;
}

static void qg_external_power_changed(struct power_supply *psy)
{
	power_supply_changed(psy);
}

static enum power_supply_property qg_props[] = {
	POWER_SUPPLY_PROP_PRESENT,
	POWER_SUPPLY_PROP_VOLTAGE_NOW,
	POWER_SUPPLY_PROP_CURRENT_NOW,
	POWER_SUPPLY_PROP_VOLTAGE_OCV,
	POWER_SUPPLY_PROP_CAPACITY,
	POWER_SUPPLY_PROP_TEMP,
	POWER_SUPPLY_PROP_STATUS,
	POWER_SUPPLY_PROP_HEALTH,
};

/*
 * Downstream o psy do QG é "bms"/TYPE_BMS e quem expõe battery é o
 * charger. Aqui é "battery" porque o bring-up read-only ainda não tem
 * SMB5; rever nome/tipo quando o charger entrar pra não duplicar.
 */
static const struct power_supply_desc qg_desc = {
	.name = "bms",
	.type = POWER_SUPPLY_TYPE_BATTERY,
	.properties = qg_props,
	.num_properties = ARRAY_SIZE(qg_props),
	.get_property = qg_get_property,
	.external_power_changed = qg_external_power_changed,
};

static int pmi632_qg_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct power_supply_config cfg = {};
	struct power_supply_battery_info *info;
	struct pmi632_qg *qg;
	u32 type;
	int rc;

	qg = devm_kzalloc(dev, sizeof(*qg), GFP_KERNEL);
	if (!qg)
		return -ENOMEM;
	qg->dev = dev;
	mutex_init(&qg->lock);
	platform_set_drvdata(pdev, qg);

	/* Regmap do pai SPMI-pmic, padrão downstream. Exige a cola SPMI
	 * (mfd criando este filho) já de pé; sem ela, -EPROBE_DEFER. */
	qg->regmap = dev_get_regmap(dev->parent, NULL);
	if (!qg->regmap)
		return -EPROBE_DEFER;

	rc = of_property_read_u32(dev->of_node, "reg", &qg->base);
	if (rc)
		return rc;
	if (qg->base != PMI632_QG_BASE) {
		dev_err(dev, "reg %#x != base QG %#x\n",
			qg->base, PMI632_QG_BASE);
		return -EINVAL;
	}

	/* Identidade: PERPH_TYPE tem que ser QG (0x0d), como downstream. */
	rc = regmap_read(qg->regmap, qg->base + QG_PERPH_TYPE_REG, &type);
	if (rc)
		return rc;
	if (type != QG_TYPE) {
		dev_err(dev, "perph type %#x != QG %#x em %#x\n",
			type, QG_TYPE, qg->base);
		return -ENODEV;
	}

	/* Canal de temp opcional: sem ele TEMP/CAPACITY degradam, não
	 * fingem valor. TODO binding io-channels (RELATORIO §5). */
	qg->bat_therm = devm_iio_channel_get(dev, "bat-therm");
	if (IS_ERR(qg->bat_therm)) {
		if (PTR_ERR(qg->bat_therm) == -EPROBE_DEFER)
			return -EPROBE_DEFER;
		dev_warn(dev, "sem canal bat-therm (%ld), TEMP=-ENODATA\n",
			 PTR_ERR(qg->bat_therm));
		qg->bat_therm = NULL;
	}

	/*
	 * SDAM opcional, só leitura. TODO nomes das cells (binding).
	 * -EPROBE_DEFER propaga: cell declarada no DT com provider
	 * ainda não bindado não pode virar NULL definitivo. Sem
	 * nvmem-cells no DT o erro é -ENOENT e segue opcional.
	 */
	qg->sdam_valid = devm_nvmem_cell_get(dev, "valid");
	if (IS_ERR(qg->sdam_valid)) {
		if (PTR_ERR(qg->sdam_valid) == -EPROBE_DEFER)
			return -EPROBE_DEFER;
		qg->sdam_valid = NULL;
	}
	qg->sdam_soc = devm_nvmem_cell_get(dev, "soc");
	if (IS_ERR(qg->sdam_soc)) {
		if (PTR_ERR(qg->sdam_soc) == -EPROBE_DEFER)
			return -EPROBE_DEFER;
		qg->sdam_soc = NULL;
	}
	qg->sdam_ocv = devm_nvmem_cell_get(dev, "ocv-uv");
	if (IS_ERR(qg->sdam_ocv)) {
		if (PTR_ERR(qg->sdam_ocv) == -EPROBE_DEFER)
			return -EPROBE_DEFER;
		qg->sdam_ocv = NULL;
	}

	/* Aloca antes de registrar: probe não falha depois do psy no ar. */
	info = devm_kzalloc(dev, sizeof(*info), GFP_KERNEL);
	if (!info)
		return -ENOMEM;

	cfg.drv_data = qg;
	cfg.of_node = dev->of_node;
	/*
	 * power-supplies no DT aponta pro charger: o core defere o
	 * registro se nenhum psy do charger existir ainda, e resolve
	 * supplied_from pelo of_node (usb ou battery, ambos com
	 * ONLINE — ver charger).
	 */
	qg->psy = devm_power_supply_register(dev, &qg_desc, &cfg);
	if (IS_ERR(qg->psy))
		return PTR_ERR(qg->psy);

	/*
	 * Tabela OCV do monitored-battery; sem ela CAPACITY degrada.
	 * Perfil tem que vir do DTBO stock Samsung, nunca de QRD.
	 * Publica sob lock: get_property concorrente vê NULL ou o
	 * info inteiro, nunca meio caminho.
	 */
	rc = power_supply_get_battery_info(qg->psy, info);
	mutex_lock(&qg->lock);
	if (rc) {
		dev_warn(dev, "sem monitored-battery (%d), CAPACITY via SDAM/-ENODATA\n",
			 rc);
		qg->info = NULL;
	} else {
		qg->info = info;
	}
	mutex_unlock(&qg->lock);

	dev_info(dev, "QG PMI632 read-only em %#x (degrau 7)\n",
		 qg->base);
	return 0;
}

static int pmi632_qg_remove(struct platform_device *pdev)
{
	struct pmi632_qg *qg = platform_get_drvdata(pdev);
	int rc = 0;

	/*
	 * dead sob lock primeiro: get_property em voo termina, o
	 * próximo vê -ENODEV, e o battery-info só é solto sem leitor.
	 * Hold preso tenta soltar pra não congelar o gauge pro
	 * próximo bind/bootloader.
	 */
	mutex_lock(&qg->lock);
	qg->dead = true;
	if (qg->hold_stuck) {
		rc = regmap_update_bits(qg->regmap,
					qg->base + QG_DATA_CTL2_REG,
					QG_BURST_AVG_HOLD_BIT, 0);
		if (rc)
			dev_warn(qg->dev,
				 "remove: clear do hold falhou: %d\n", rc);
		else
			qg->hold_stuck = false;
	}
	if (qg->info) {
		power_supply_put_battery_info(qg->psy, qg->info);
		qg->info = NULL;
	}
	mutex_unlock(&qg->lock);
	return rc;
}

/*
 * TODO binding: compatible é proposta local. Alinhar com o binding do
 * qcom_qg upstream (PMI632/PM6150, nov/2026) antes de escrever DTS —
 * este esqueleto valida registrador, não funda binding rival.
 * IRQs downstream (batt-missing/vbat-low/vbat-empty/fifo-done/good-ocv)
 * ficam pra quando houver power_supply_changed() por evento; bring-up
 * read-only polla via get_property.
 */
static const struct of_device_id pmi632_qg_of_match[] = {
	{ .compatible = "qcom,pmi632-qg" },
	{ }
};
MODULE_DEVICE_TABLE(of, pmi632_qg_of_match);

static struct platform_driver pmi632_qg_driver = {
	.probe = pmi632_qg_probe,
	.remove = pmi632_qg_remove,
	.driver = {
		.name = "qcom-pmi632-qg",
		.of_match_table = pmi632_qg_of_match,
	},
};
module_platform_driver(pmi632_qg_driver);

MODULE_DESCRIPTION("PMI632 QGauge read-only (degrau 7 A01)");
MODULE_LICENSE("GPL");
