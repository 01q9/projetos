// SPDX-License-Identifier: GPL-2.0-only
/*
 * QPNP LCDB regulator driver -- perfil fixo PMI632 (A01/SDM439).
 *
 * Backport enxuto do downstream 4.9
 * (a01-kernel-v13-clean-ksu-modern/kernel-src/drivers/regulator/
 * qpnp-lcdb-regulator.c, 2410 linhas) para a ACK android13-5.10,
 * seguindo as podas do degrau 3.5 frente 05 (RELATORIO.md §7):
 *
 *  - So o ramo PMI632/PM855L: BST (boost comum) + LDO (bias positivo,
 *    "lab") + NCP (charge-pump inversora, "ibb", magnitude) num unico
 *    periferico SPMI (0xec00 no SID 3 do PMI632), MODULE_EN unico.
 *  - Sem ramo PM660L (mascaras de 5 bits, headroom 200 mV, enable_wa,
 *    NCP_SCP, unlock seguro 0xd0), sem TTW (0x40, enter/exit, parse),
 *    sem classe sysfs lcd_bias/secure_mode (class_attrs nem existe
 *    mais na ACK) e sem qpnp-revid (nao existe na ACK): o perfil
 *    PMI632 e fixo neste arquivo -- FORCE_PD WA ligado, headroom do
 *    BST 150 mV, mascara BST GENMASK(5,0) passo 25 mV, off_on_delay
 *    20 ms. O compatible continua "qcom,qpnp-lcdb-regulator" para o
 *    DT downstream e a documentacao casarem; nao use este driver
 *    num PMIC que nao seja PMI632/PM855L sem revisar o perfil.
 *  - module_platform_driver normal (downstream era arch_initcall).
 *
 * Setpoint: DESCONHECIDO e nao inventado aqui. O DT do A01 nao tem
 * qcom,ldo/ncp-voltage-mv e este driver ignora essas propriedades de
 * proposito: quem fixa lab/ibb e o valor ja presente nos
 * registradores quando o kernel sobe (OTP do PMI632 e/ou o que o
 * bootloader programou), lido de volta no probe (0x71/0x81/0x41) e
 * impresso no log. A faixa do painel (4,6-6,0 V) e so faixa, nao
 * setpoint. Propriedades DT opcionais do downstream (pd/ilim/ps/
 * soft-start/pwrdn-delay/headroom) tambem nao sao parseadas: o DT
 * do A01 nao pede nenhuma, e parte do codigo downstream delas tinha
 * bugs de sobrescrita de val (ilim/ps_threshold). Debounce e
 * soft-start sao lidos de volta para o poll do enable, igual ao
 * downstream.
 *
 * Copyright (c) 2016-2020, The Linux Foundation. All rights reserved.
 */

#include <linux/delay.h>
#include <linux/interrupt.h>
#include <linux/irq.h>
#include <linux/kernel.h>
#include <linux/ktime.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/regulator/driver.h>
#include <linux/regulator/machine.h>
#include <linux/regulator/of_regulator.h>

/* Registradores (offset sobre a base do periferico, ex. 0xec00) */
#define LCDB_STS1_REG			0x08	/* STS1..STS6: dump em falha */

#define LCDB_INT_RT_STATUS_REG		0x10
#define VREG_OK_RT_STS_BIT		BIT(0)
#define SC_ERROR_RT_STS_BIT		BIT(1)

#define LCDB_BST_OUTPUT_VOLTAGE_REG	0x41
#define BST_OUTPUT_VOLTAGE_MASK		GENMASK(5, 0)	/* PMI632: 6 bits */

#define LCDB_MODULE_RDY_REG		0x45
#define MODULE_RDY_BIT			BIT(7)

#define LCDB_ENABLE_CTL1_REG		0x46
#define MODULE_EN_BIT			BIT(7)	/* liga BST+LDO+NCP juntos */

#define LCDB_BST_VREG_OK_CTL_REG	0x55
#define LCDB_BST_SS_CTL_REG		0x5b	/* soft-start BST (ramo PMI632) */

#define LCDB_LDO_OUTPUT_VOLTAGE_REG	0x71
#define LCDB_LDO_VREG_OK_CTL_REG	0x75
#define LCDB_LDO_FORCE_PD_CTL_REG	0x79	/* WA PMI632: descarga rapida */
#define LDO_FORCE_PD_MODE		BIT(7)
#define LDO_FORCE_PD_EN_BIT		BIT(0)
#define LCDB_LDO_SOFT_START_CTL_REG	0x7f

#define LCDB_NCP_OUTPUT_VOLTAGE_REG	0x81
#define LCDB_NCP_VREG_OK_CTL_REG	0x85
#define LCDB_NCP_SOFT_START_CTL_REG	0x8f

#define SET_OUTPUT_VOLTAGE_MASK		GENMASK(4, 0)
#define VREG_OK_DEB_MASK		GENMASK(1, 0)
#define SOFT_START_MASK			GENMASK(1, 0)

/* Perfil PMI632 fixo (downstream: PMI632_SUBTYPE/PM855L_SUBTYPE) */
#define BST_HEADROOM_MV			150
#define LCDB_OFF_ON_DELAY_US		20000

/*
 * Tensoes (downstream qpnp_lcdb_set/get_voltage): LDO/NCP 4,0-6,0 V,
 * codigo 0x00-0x09 = 4,00 V + codigo*100 mV, 0x0a-0x1f = 4,95 V +
 * (codigo-0x0a)*50 mV. BST 4,70-6,275 V, 4,70 V + codigo*25 mV.
 * NCP e magnitude: a saida real e negativa.
 */
#define MIN_VOLTAGE_MV			4000
#define MAX_VOLTAGE_MV			6000
#define VOLTAGE_MIN_STEP_100_MV		4000
#define VOLTAGE_MIN_STEP_50_MV		4950
#define VOLTAGE_STEP_100_MV		100
#define VOLTAGE_STEP_50_MV		50
#define VOLTAGE_STEP_50MV_OFFSET	0xa
#define MIN_BST_VOLTAGE_MV		4700
#define MAX_BST_VOLTAGE_MV		6275
#define BST_VOLTAGE_STEP_MV		25

/* Step-ramp do enable (qcom,voltage-step-ramp no DT do A01) */
#define VOLTAGE_START_MV		4500
#define VOLTAGE_STEP_MV			500

/* Protecao de curto-circuito (IRQ sc-irq) */
#define LCDB_SC_RESET_CNT_DLY_US	1000000
#define LCDB_SC_CNT_MAX			10

enum lcdb_output {
	LCDB_LDO = 0,
	LCDB_NCP,
	LCDB_BST,
	LCDB_LDO_NCP,
};

static const u16 lcdb_voltage_reg[] = {
	[LCDB_LDO] = LCDB_LDO_OUTPUT_VOLTAGE_REG,
	[LCDB_NCP] = LCDB_NCP_OUTPUT_VOLTAGE_REG,
};

static const char * const lcdb_output_name[] = {
	[LCDB_LDO] = "LDO",
	[LCDB_NCP] = "NCP",
};

static const u32 soft_start_us[] = { 0, 500, 1000, 2000 };
static const u32 dbc_us[] = { 2, 4, 16, 32 };

struct qpnp_lcdb {
	struct device *dev;
	struct regmap *regmap;
	u32 base;
	int sc_irq;

	bool voltage_step_ramp;
	bool lcdb_enabled;	/* estado do MODULE_EN (conjunto) */
	bool lcdb_sc_disable;	/* SC repetido: desligado ate reboot */
	bool force_pd_on;	/* WA force pull-down aplicado, clear pendente */
	bool removed;		/* remove em curso: nao religar */
	int enable_count;	/* consumidores LDO+NCP com enable ativo */
	int sc_count;
	ktime_t sc_module_enable_time;

	struct mutex lcdb_mutex;

	/* Alvos: read-back do probe, so mudam via set_voltage */
	int voltage_mv[2];		/* [LCDB_LDO], [LCDB_NCP] */
	int prev_voltage_mv[2];
	int bst_voltage_mv;
	int soft_start_us[2];
	int vreg_ok_dbc_us[2];
	int bst_soft_start_us;
	int bst_vreg_ok_dbc_us;

	struct device_node *node[2];
	struct regulator_desc rdesc[2];
};

static int qpnp_lcdb_read(struct qpnp_lcdb *lcdb, u16 addr, u8 *value,
			  u8 count)
{
	int rc = regmap_bulk_read(lcdb->regmap, addr, value, count);

	if (rc < 0)
		dev_err(lcdb->dev, "Failed to read from addr=0x%02x rc=%d\n",
			addr, rc);
	return rc;
}

static int qpnp_lcdb_write(struct qpnp_lcdb *lcdb, u16 addr, u8 *value,
			   u8 count)
{
	int rc = regmap_bulk_write(lcdb->regmap, addr, value, count);

	if (rc < 0)
		dev_err(lcdb->dev, "Failed to write to addr=0x%02x rc=%d\n",
			addr, rc);
	return rc;
}

static int qpnp_lcdb_masked_write(struct qpnp_lcdb *lcdb, u16 addr, u8 mask,
				  u8 value)
{
	int rc = regmap_update_bits(lcdb->regmap, addr, mask, value);

	if (rc < 0)
		dev_err(lcdb->dev,
			"Failed to write addr=0x%02x value=0x%02x rc=%d\n",
			addr, value, rc);
	return rc;
}

static bool is_lcdb_enabled(struct qpnp_lcdb *lcdb)
{
	u8 val = 0;
	int rc = qpnp_lcdb_read(lcdb, lcdb->base + LCDB_ENABLE_CTL1_REG,
				&val, 1);

	if (rc < 0)
		dev_err(lcdb->dev, "Failed to read ENABLE_CTL1 rc=%d\n", rc);

	return rc ? false : !!(val & MODULE_EN_BIT);
}

static void dump_status_registers(struct qpnp_lcdb *lcdb)
{
	u8 sts[6] = { 0 };
	int rc;

	/* Status precisa ser escrito (qualquer valor) antes de ler */
	rc = qpnp_lcdb_write(lcdb, lcdb->base + LCDB_STS1_REG, sts, 6);
	if (rc < 0)
		return;
	rc = qpnp_lcdb_read(lcdb, lcdb->base + LCDB_STS1_REG, sts, 6);
	if (rc < 0)
		return;
	dev_err(lcdb->dev,
		"STS1=0x%02x STS2=0x%02x STS3=0x%02x STS4=0x%02x STS5=0x%02x STS6=0x%02x\n",
		sts[0], sts[1], sts[2], sts[3], sts[4], sts[5]);
}

/*
 * Vbst = max(Vldo, |Vncp|) + headroom, clamp [4,70; 6,275] V, escrito
 * antes de cada escrita LDO/NCP (downstream). Os alvos em voltage_mv[]
 * sao os finais, entao durante o step-ramp o BST ja fica no nivel do
 * alvo, igual ao downstream.
 */
static int qpnp_lcdb_set_bst_voltage(struct qpnp_lcdb *lcdb, int voltage_mv)
{
	int bst_voltage_mv, rc;
	u8 val;

	bst_voltage_mv = max(voltage_mv,
			     max(lcdb->voltage_mv[LCDB_LDO],
				 lcdb->voltage_mv[LCDB_NCP]));
	bst_voltage_mv += BST_HEADROOM_MV;
	bst_voltage_mv = clamp(bst_voltage_mv, MIN_BST_VOLTAGE_MV,
			       MAX_BST_VOLTAGE_MV);

	if (bst_voltage_mv == lcdb->bst_voltage_mv)
		return 0;

	val = DIV_ROUND_UP(bst_voltage_mv - MIN_BST_VOLTAGE_MV,
			   BST_VOLTAGE_STEP_MV);
	rc = qpnp_lcdb_masked_write(lcdb,
				    lcdb->base + LCDB_BST_OUTPUT_VOLTAGE_REG,
				    BST_OUTPUT_VOLTAGE_MASK, val);
	if (rc < 0) {
		dev_err(lcdb->dev, "Failed to set boost voltage %dmV rc=%d\n",
			bst_voltage_mv, rc);
		return rc;
	}

	/* Guarda o valor realmente codificado, nao o pedido */
	lcdb->bst_voltage_mv = MIN_BST_VOLTAGE_MV + val * BST_VOLTAGE_STEP_MV;
	dev_dbg(lcdb->dev, "Boost voltage set = %dmV (0x%02x = 0x%02x)\n",
		lcdb->bst_voltage_mv, LCDB_BST_OUTPUT_VOLTAGE_REG, val);
	return 0;
}

static int qpnp_lcdb_get_bst_voltage(struct qpnp_lcdb *lcdb, int *voltage_mv)
{
	u8 val;
	int rc = qpnp_lcdb_read(lcdb,
				lcdb->base + LCDB_BST_OUTPUT_VOLTAGE_REG,
				&val, 1);

	if (rc < 0) {
		dev_err(lcdb->dev, "Failed to read BST voltage rc=%d\n", rc);
		return rc;
	}

	val &= BST_OUTPUT_VOLTAGE_MASK;
	*voltage_mv = MIN_BST_VOLTAGE_MV + val * BST_VOLTAGE_STEP_MV;
	return 0;
}

/* Caller segura lcdb_mutex (enable/set_voltage/SC). */
static int qpnp_lcdb_set_voltage(struct qpnp_lcdb *lcdb, int voltage_mv,
				 enum lcdb_output type)
{
	u16 offset = lcdb_voltage_reg[type];
	u8 val;
	int rc;

	if (voltage_mv < MIN_VOLTAGE_MV || voltage_mv > MAX_VOLTAGE_MV) {
		dev_err(lcdb->dev, "Invalid voltage %dmV (min=%d max=%d)\n",
			voltage_mv, MIN_VOLTAGE_MV, MAX_VOLTAGE_MV);
		return -EINVAL;
	}

	rc = qpnp_lcdb_set_bst_voltage(lcdb, voltage_mv);
	if (rc < 0)
		return rc;

	if (voltage_mv < VOLTAGE_MIN_STEP_50_MV) {
		val = DIV_ROUND_UP(voltage_mv - VOLTAGE_MIN_STEP_100_MV,
				   VOLTAGE_STEP_100_MV);
	} else {
		val = DIV_ROUND_UP(voltage_mv - VOLTAGE_MIN_STEP_50_MV,
				   VOLTAGE_STEP_50_MV);
		val += VOLTAGE_STEP_50MV_OFFSET;
	}

	rc = qpnp_lcdb_masked_write(lcdb, lcdb->base + offset,
				    SET_OUTPUT_VOLTAGE_MASK, val);
	if (rc < 0)
		dev_err(lcdb->dev, "Failed to set %s voltage %dmV rc=%d\n",
			lcdb_output_name[type], voltage_mv, rc);
	else
		dev_dbg(lcdb->dev, "%s voltage set = %dmV (0x%02x = 0x%02x)\n",
			lcdb_output_name[type], voltage_mv, offset, val);
	return rc;
}

static int qpnp_lcdb_get_voltage(struct qpnp_lcdb *lcdb, int *voltage_mv,
				 enum lcdb_output type)
{
	u16 offset;
	u8 val;
	int rc;

	if (type == LCDB_BST)
		return qpnp_lcdb_get_bst_voltage(lcdb, voltage_mv);

	offset = lcdb_voltage_reg[type];
	rc = qpnp_lcdb_read(lcdb, lcdb->base + offset, &val, 1);
	if (rc < 0) {
		dev_err(lcdb->dev, "Failed to read %s voltage rc=%d\n",
			lcdb_output_name[type], rc);
		return rc;
	}

	val &= SET_OUTPUT_VOLTAGE_MASK;
	if (val < VOLTAGE_STEP_50MV_OFFSET)
		*voltage_mv = VOLTAGE_MIN_STEP_100_MV +
			      val * VOLTAGE_STEP_100_MV;
	else
		*voltage_mv = VOLTAGE_MIN_STEP_50_MV +
			      (val - VOLTAGE_STEP_50MV_OFFSET) *
			      VOLTAGE_STEP_50_MV;

	dev_dbg(lcdb->dev, "%s voltage read-back = %dmV (0x%02x = 0x%02x)\n",
		lcdb_output_name[type], *voltage_mv, offset, val);
	return 0;
}

/* Sobe em degraus de 500 mV a cada ~1 ms ate o(s) alvo(s). */
static int qpnp_lcdb_set_voltage_step(struct qpnp_lcdb *lcdb,
				      int voltage_start_mv,
				      enum lcdb_output type)
{
	int i, rc = 0;

	for (i = voltage_start_mv; ; i += VOLTAGE_STEP_MV) {
		if (type == LCDB_LDO_NCP) {
			rc = qpnp_lcdb_set_voltage(lcdb,
				min(lcdb->voltage_mv[LCDB_LDO], i), LCDB_LDO);
			if (rc < 0)
				return rc;
			rc = qpnp_lcdb_set_voltage(lcdb,
				min(lcdb->voltage_mv[LCDB_NCP], i), LCDB_NCP);
			if (rc < 0)
				return rc;
			if (i >= lcdb->voltage_mv[LCDB_LDO] &&
			    i >= lcdb->voltage_mv[LCDB_NCP])
				break;
		} else {
			rc = qpnp_lcdb_set_voltage(lcdb,
				min(lcdb->voltage_mv[type], i), type);
			if (rc < 0)
				return rc;
			if (i >= lcdb->voltage_mv[type])
				break;
		}
		usleep_range(1000, 1100);
	}

	return rc;
}

static int qpnp_lcdb_hw_disable(struct qpnp_lcdb *lcdb);

/* Caller segura lcdb_mutex. */
static int qpnp_lcdb_hw_enable(struct qpnp_lcdb *lcdb)
{
	int rc, timeout, delay;
	int start_mv[2];
	bool module_en_written = false;
	bool vreg_ok = false;
	u8 val;

	if (lcdb->removed)
		return -ENODEV;
	if (lcdb->lcdb_enabled)
		return 0;
	if (lcdb->lcdb_sc_disable) {
		dev_err(lcdb->dev,
			"LCDB disabled by repeated short-circuit, not enabling\n");
		return -EIO;
	}

	/*
	 * Clear do force pull-down pode ter falhado num disable
	 * anterior (modulo ja desligado). Limpar antes de religar,
	 * senao o LDO sobe com a descarga forcada aplicada.
	 */
	if (lcdb->force_pd_on) {
		val = 0;
		rc = qpnp_lcdb_write(lcdb,
				     lcdb->base + LCDB_LDO_FORCE_PD_CTL_REG,
				     &val, 1);
		if (rc < 0)
			return rc;
		lcdb->force_pd_on = false;
	}

	if (lcdb->voltage_step_ramp) {
		/*
		 * Programa LDO e NCP pra min(alvo, 4,5 V) antes de ligar.
		 * Downstream reusava uma variavel so pros dois e podia
		 * programar o NCP com o start do LDO; aqui cada um tem o
		 * seu.
		 */
		start_mv[LCDB_LDO] = min(lcdb->voltage_mv[LCDB_LDO],
					 VOLTAGE_START_MV);
		start_mv[LCDB_NCP] = min(lcdb->voltage_mv[LCDB_NCP],
					 VOLTAGE_START_MV);
		rc = qpnp_lcdb_set_voltage(lcdb, start_mv[LCDB_LDO], LCDB_LDO);
		if (rc < 0)
			return rc;
		rc = qpnp_lcdb_set_voltage(lcdb, start_mv[LCDB_NCP], LCDB_NCP);
		if (rc < 0)
			return rc;
	}

	val = MODULE_EN_BIT;
	rc = qpnp_lcdb_write(lcdb, lcdb->base + LCDB_ENABLE_CTL1_REG, &val, 1);
	if (rc < 0)
		goto fail_enable;
	module_en_written = true;

	/* Poll de VREG_OK: 10 tentativas, sleep = soft-starts + debounces */
	delay = lcdb->bst_soft_start_us + lcdb->soft_start_us[LCDB_LDO] +
		lcdb->soft_start_us[LCDB_NCP] + lcdb->bst_vreg_ok_dbc_us +
		lcdb->vreg_ok_dbc_us[LCDB_LDO] +
		lcdb->vreg_ok_dbc_us[LCDB_NCP];
	for (timeout = 10; timeout > 0; timeout--) {
		rc = qpnp_lcdb_read(lcdb, lcdb->base + LCDB_INT_RT_STATUS_REG,
				    &val, 1);
		if (rc < 0) {
			dev_err(lcdb->dev,
				"Failed to poll for vreg-ok status rc=%d\n", rc);
			goto fail_enable;
		}
		if (val & VREG_OK_RT_STS_BIT) {
			vreg_ok = true;
			break;
		}
		usleep_range(delay, delay + 100);
	}
	if (!vreg_ok) {
		dev_err(lcdb->dev, "lcdb-vreg-ok status failed to change\n");
		rc = -ETIMEDOUT;
		goto fail_enable;
	}

	lcdb->lcdb_enabled = true;

	if (lcdb->voltage_step_ramp) {
		usleep_range(10000, 11000);
		rc = qpnp_lcdb_set_voltage_step(lcdb,
				min(start_mv[LCDB_LDO], start_mv[LCDB_NCP]) +
				VOLTAGE_STEP_MV, LCDB_LDO_NCP);
		if (rc < 0) {
			int rc2;

			dev_err(lcdb->dev,
				"Failed to ramp LCDB voltage rc=%d\n", rc);
			/*
			 * O enable falhou pro consumidor (enable_count
			 * nao avanca e o core tambem nao), entao o
			 * modulo nao pode ficar ligado sem dono:
			 * desliga de volta. Se o disable tambem
			 * falhar, lcdb_enabled continua true e o
			 * proximo enable adota o modulo ligado em
			 * vez de fingir que esta desligado.
			 */
			rc2 = qpnp_lcdb_hw_disable(lcdb);
			if (rc2 < 0)
				dev_err(lcdb->dev,
					"Failed to disable LCDB after ramp failure rc=%d\n",
					rc2);
			return rc;
		}
	}

	dev_dbg(lcdb->dev, "lcdb enabled successfully!\n");
	return 0;

fail_enable:
	dump_status_registers(lcdb);
	/*
	 * Divergencia consciente do downstream, que deixava o modulo
	 * ligado no caminho de falha: aqui MODULE_EN e limpo pra o
	 * estado do hardware bater com lcdb_enabled=false e um novo
	 * enable poder tentar de novo.
	 */
	if (module_en_written) {
		int rc2;

		val = 0;
		rc2 = qpnp_lcdb_write(lcdb,
				      lcdb->base + LCDB_ENABLE_CTL1_REG,
				      &val, 1);
		/*
		 * Se nem limpar o MODULE_EN deu, o hardware pode
		 * estar ligado: registrar enabled pra o proximo
		 * enable adotar e o remove tentar desligar, em
		 * vez de divergir fingindo desligado.
		 */
		lcdb->lcdb_enabled = rc2 < 0;
		if (rc2 < 0)
			dev_err(lcdb->dev,
				"Failed to clear MODULE_EN after enable failure rc=%d\n",
				rc2);
	} else {
		lcdb->lcdb_enabled = false;
	}
	dev_err(lcdb->dev, "Failed to enable lcdb rc=%d\n", rc);
	return rc;
}

/* Caller segura lcdb_mutex. */
static int qpnp_lcdb_hw_disable(struct qpnp_lcdb *lcdb)
{
	int rc = 0, rc2;
	u8 val;

	if (!lcdb->lcdb_enabled && !lcdb->force_pd_on)
		return 0;

	if (lcdb->lcdb_enabled) {
		/* WA PMI632: force pull-down do LDO pra descarga rapida */
		val = LDO_FORCE_PD_MODE | LDO_FORCE_PD_EN_BIT;
		rc = qpnp_lcdb_write(lcdb,
				     lcdb->base + LCDB_LDO_FORCE_PD_CTL_REG,
				     &val, 1);
		if (rc < 0)
			return rc;
		lcdb->force_pd_on = true;

		val = 0;
		rc = qpnp_lcdb_write(lcdb,
				     lcdb->base + LCDB_ENABLE_CTL1_REG,
				     &val, 1);
		if (rc < 0)
			dev_err(lcdb->dev, "Failed to disable lcdb rc=%d\n",
				rc);
		else
			lcdb->lcdb_enabled = false;

		/* Espera 10 ms pra descarga do LDO */
		usleep_range(10000, 11000);
	}

	/*
	 * Limpa o force pull-down. Tambem e' o retry quando um
	 * disable anterior desligou o modulo mas falhou aqui:
	 * force_pd_on fica true e um novo disable/enable tenta
	 * limpar de novo em vez de esquecer o WA aplicado.
	 */
	val = 0;
	rc2 = qpnp_lcdb_write(lcdb, lcdb->base + LCDB_LDO_FORCE_PD_CTL_REG,
			      &val, 1);
	if (rc2 < 0) {
		dev_err(lcdb->dev,
			"Failed to clear LDO force pull-down rc=%d\n", rc2);
		if (!rc)
			rc = rc2;
	} else {
		lcdb->force_pd_on = false;
	}

	return rc;
}

/*
 * LDO e NCP compartilham o modulo: refcount proprio pra disable de
 * um nao desligar o conjunto enquanto o outro consumidor esta ativo
 * (downstream desligava direto).
 */
static int qpnp_lcdb_regulator_enable(struct regulator_dev *rdev)
{
	struct qpnp_lcdb *lcdb = rdev_get_drvdata(rdev);
	int rc = 0;

	mutex_lock(&lcdb->lcdb_mutex);
	/*
	 * Liga se o hardware esta desligado, mesmo com
	 * enable_count > 0: um disable parcial (MODULE_EN limpo,
	 * clear do force pull-down falhou) ou o SC podem ter
	 * desligado o modulo com consumidores ainda contados, e
	 * um enable novo nao pode fingir sucesso com o HW off.
	 * Modulo ja ligado pelo bootloader e' adotado sem tocar.
	 */
	if (!lcdb->lcdb_enabled)
		rc = qpnp_lcdb_hw_enable(lcdb);
	else if (lcdb->removed)
		rc = -ENODEV;
	if (!rc)
		lcdb->enable_count++;
	mutex_unlock(&lcdb->lcdb_mutex);

	return rc;
}

static int qpnp_lcdb_regulator_disable(struct regulator_dev *rdev)
{
	struct qpnp_lcdb *lcdb = rdev_get_drvdata(rdev);
	int rc = 0;

	mutex_lock(&lcdb->lcdb_mutex);
	if (lcdb->enable_count > 1) {
		lcdb->enable_count--;
	} else if (lcdb->enable_count == 1) {
		rc = qpnp_lcdb_hw_disable(lcdb);
		/*
		 * So decrementa em sucesso, igual ao core (que nao
		 * decrementa use_count se a op falha): em erro a
		 * contagem fica e um disable repetido tenta de
		 * novo, em vez de o HW ficar ligado sem dono.
		 */
		if (!rc)
			lcdb->enable_count--;
	}
	mutex_unlock(&lcdb->lcdb_mutex);

	return rc;
}

static int qpnp_lcdb_regulator_is_enabled(struct regulator_dev *rdev)
{
	struct qpnp_lcdb *lcdb = rdev_get_drvdata(rdev);

	return lcdb->lcdb_enabled;
}

static int qpnp_lcdb_regulator_set_voltage(struct regulator_dev *rdev,
					   int min_uV, int max_uV,
					   unsigned int *selector)
{
	struct qpnp_lcdb *lcdb = rdev_get_drvdata(rdev);
	enum lcdb_output type = rdev_get_id(rdev);
	int rc;

	/*
	 * Igual ao downstream: alvo = min_uV. Sem list_voltage nas ops
	 * de proposito -- e isso que fazia o MDSS downstream nao chamar
	 * set_voltage e preservar o read-back. Consumidor que chamar
	 * com faixa larga (ex. 4,6-6,0 V) esta pedindo 4,6 V de
	 * verdade; nao faca isso sem setpoint medido.
	 */
	if (min_uV > max_uV)
		return -EINVAL;

	mutex_lock(&lcdb->lcdb_mutex);
	if (lcdb->removed) {
		mutex_unlock(&lcdb->lcdb_mutex);
		return -ENODEV;
	}
	lcdb->voltage_mv[type] = min_uV / 1000;
	if (lcdb->voltage_step_ramp)
		rc = qpnp_lcdb_set_voltage_step(lcdb,
				lcdb->prev_voltage_mv[type] + VOLTAGE_STEP_MV,
				type);
	else
		rc = qpnp_lcdb_set_voltage(lcdb, lcdb->voltage_mv[type], type);
	if (rc < 0) {
		int rc2;

		dev_err(lcdb->dev, "Failed to set %s voltage rc=%d\n",
			lcdb_output_name[type], rc);
		/*
		 * Alvo nao aplicado: volta pro anterior no estado
		 * e tenta voltar no registrador tambem -- um ramp
		 * que falhou no meio deixou o HW num degrau
		 * intermediario divergindo de prev_voltage_mv.
		 * Best effort: se o barramento esta fora, registra
		 * e o proximo enable com step-ramp reprograma.
		 */
		lcdb->voltage_mv[type] = lcdb->prev_voltage_mv[type];
		rc2 = qpnp_lcdb_set_voltage(lcdb, lcdb->voltage_mv[type],
					    type);
		if (rc2 < 0)
			dev_err(lcdb->dev,
				"Failed to restore %s voltage %dmV rc=%d\n",
				lcdb_output_name[type],
				lcdb->voltage_mv[type], rc2);
	} else {
		lcdb->prev_voltage_mv[type] = lcdb->voltage_mv[type];
	}
	mutex_unlock(&lcdb->lcdb_mutex);

	return rc;
}

static int qpnp_lcdb_regulator_get_voltage(struct regulator_dev *rdev)
{
	struct qpnp_lcdb *lcdb = rdev_get_drvdata(rdev);
	int voltage_mv, rc;

	rc = qpnp_lcdb_get_voltage(lcdb, &voltage_mv, rdev_get_id(rdev));
	if (rc < 0)
		return rc;

	return voltage_mv * 1000;
}

static const struct regulator_ops qpnp_lcdb_ops = {
	.enable = qpnp_lcdb_regulator_enable,
	.disable = qpnp_lcdb_regulator_disable,
	.is_enabled = qpnp_lcdb_regulator_is_enabled,
	.set_voltage = qpnp_lcdb_regulator_set_voltage,
	.get_voltage = qpnp_lcdb_regulator_get_voltage,
	/* Sem list_voltage/count_voltages: ver set_voltage acima. */
};

static int qpnp_lcdb_handle_sc_event(struct qpnp_lcdb *lcdb)
{
	s64 elapsed_time_us;
	int rc;

	mutex_lock(&lcdb->lcdb_mutex);

	/*
	 * SC so faz sentido com o modulo ligado. Downstream chamava
	 * disable (no-op se desligado) e depois enable, ligando o LCDB
	 * num IRQ espurio com o modulo desligado.
	 */
	if (!lcdb->lcdb_enabled || lcdb->removed) {
		mutex_unlock(&lcdb->lcdb_mutex);
		return 0;
	}

	rc = qpnp_lcdb_hw_disable(lcdb);
	if (rc < 0) {
		dev_err(lcdb->dev, "Failed to disable lcdb rc=%d\n", rc);
		goto unlock_mutex;
	}

	/* SC repetido >10x dentro de 1 s: desliga ate reboot */
	elapsed_time_us = ktime_us_delta(ktime_get(),
					 lcdb->sc_module_enable_time);
	if (elapsed_time_us > LCDB_SC_RESET_CNT_DLY_US) {
		lcdb->sc_count = 0;
	} else if (lcdb->sc_count > LCDB_SC_CNT_MAX) {
		dev_err(lcdb->dev,
			"SC triggered %d times, disabling LCDB forever!\n",
			lcdb->sc_count);
		lcdb->lcdb_sc_disable = true;
		goto unlock_mutex;
	}
	lcdb->sc_count++;
	lcdb->sc_module_enable_time = ktime_get();

	/* Delay pro SC limpar */
	usleep_range(10000, 10100);

	rc = qpnp_lcdb_hw_enable(lcdb);
	if (rc < 0)
		dev_err(lcdb->dev, "Failed to enable lcdb rc=%d\n", rc);

unlock_mutex:
	mutex_unlock(&lcdb->lcdb_mutex);
	return rc;
}

static irqreturn_t qpnp_lcdb_sc_irq_handler(int irq, void *data)
{
	struct qpnp_lcdb *lcdb = data;
	u8 val;
	int rc;

	rc = qpnp_lcdb_read(lcdb, lcdb->base + LCDB_INT_RT_STATUS_REG,
			    &val, 1);
	if (rc < 0 || !(val & SC_ERROR_RT_STS_BIT))
		return IRQ_HANDLED;

	/*
	 * Blanking de 2 ms e confirma SC_ERROR de novo antes de agir
	 * (caminho sem TTW do downstream; o ramo touch-wake/STS3/STS4
	 * saiu junto com o TTW).
	 */
	usleep_range(2000, 2100);
	rc = qpnp_lcdb_read(lcdb, lcdb->base + LCDB_INT_RT_STATUS_REG,
			    &val, 1);
	if (rc < 0 || !(val & SC_ERROR_RT_STS_BIT))
		return IRQ_HANDLED;

	qpnp_lcdb_handle_sc_event(lcdb);
	return IRQ_HANDLED;
}

static int qpnp_lcdb_read_timing(struct qpnp_lcdb *lcdb, u16 dbc_reg,
				 u16 ss_reg, int *dbc_us_out, int *ss_us_out)
{
	u8 val;
	int rc;

	rc = qpnp_lcdb_read(lcdb, lcdb->base + dbc_reg, &val, 1);
	if (rc < 0)
		return rc;
	*dbc_us_out = dbc_us[val & VREG_OK_DEB_MASK];

	rc = qpnp_lcdb_read(lcdb, lcdb->base + ss_reg, &val, 1);
	if (rc < 0)
		return rc;
	*ss_us_out = soft_start_us[val & SOFT_START_MASK];

	return 0;
}

static int qpnp_lcdb_regulator_register(struct qpnp_lcdb *lcdb,
					enum lcdb_output type)
{
	struct regulator_init_data *init_data;
	struct regulator_config cfg = {};
	struct regulator_dev *rdev;
	struct regulator_desc *rdesc = &lcdb->rdesc[type];

	rdesc->id = type;
	rdesc->ops = &qpnp_lcdb_ops;
	rdesc->type = REGULATOR_VOLTAGE;
	rdesc->owner = THIS_MODULE;
	rdesc->off_on_delay = LCDB_OFF_ON_DELAY_US;

	init_data = of_get_regulator_init_data(lcdb->dev, lcdb->node[type],
					       rdesc);
	if (!init_data) {
		dev_err(lcdb->dev, "Failed to get regulator_init_data for %s\n",
			lcdb_output_name[type]);
		return -ENOMEM;
	}
	if (!init_data->constraints.name) {
		dev_err(lcdb->dev, "%s regulator name missing\n",
			lcdb_output_name[type]);
		return -EINVAL;
	}
	rdesc->name = init_data->constraints.name;
	init_data->constraints.valid_ops_mask |= REGULATOR_CHANGE_VOLTAGE |
						 REGULATOR_CHANGE_STATUS;

	cfg.dev = lcdb->dev;
	cfg.init_data = init_data;
	cfg.driver_data = lcdb;
	cfg.of_node = lcdb->node[type];

	rdev = devm_regulator_register(lcdb->dev, rdesc, &cfg);
	if (IS_ERR(rdev)) {
		dev_err(lcdb->dev, "Failed to register lcdb_%s regulator rc=%ld\n",
			lcdb_output_name[type], PTR_ERR(rdev));
		return PTR_ERR(rdev);
	}

	return 0;
}

static int qpnp_lcdb_parse_dt(struct qpnp_lcdb *lcdb,
			      struct platform_device *pdev)
{
	struct device_node *node = pdev->dev.of_node;
	struct device_node *temp;
	const char *label;
	int rc;

	for_each_available_child_of_node(node, temp) {
		rc = of_property_read_string(temp, "label", &label);
		if (rc < 0) {
			dev_err(lcdb->dev, "Failed to read label rc=%d\n", rc);
			of_node_put(temp);
			return rc;
		}

		if (!strcmp(label, "ldo")) {
			if (lcdb->node[LCDB_LDO]) {
				of_node_put(temp);
				return -EINVAL;
			}
			lcdb->node[LCDB_LDO] = of_node_get(temp);
		} else if (!strcmp(label, "ncp")) {
			if (lcdb->node[LCDB_NCP]) {
				of_node_put(temp);
				return -EINVAL;
			}
			lcdb->node[LCDB_NCP] = of_node_get(temp);
		} else if (!strcmp(label, "bst")) {
			/*
			 * BST nao vira regulator registrado e o perfil e
			 * fixo: o no so e aceito pra casar com o DT
			 * downstream, nada e lido dele.
			 */
			continue;
		} else {
			dev_err(lcdb->dev, "Failed to identify label %s\n",
				label);
			of_node_put(temp);
			return -EINVAL;
		}
	}

	if (!lcdb->node[LCDB_LDO] || !lcdb->node[LCDB_NCP]) {
		dev_err(lcdb->dev, "Missing ldo/ncp child node\n");
		return -EINVAL;
	}

	lcdb->voltage_step_ramp =
		of_property_read_bool(node, "qcom,voltage-step-ramp");

	lcdb->sc_irq = platform_get_irq_byname(pdev, "sc-irq");
	if (lcdb->sc_irq == -EPROBE_DEFER)
		return lcdb->sc_irq;
	if (lcdb->sc_irq < 0)
		dev_warn(lcdb->dev,
			 "sc-irq not defined, short-circuit protection off\n");

	return 0;
}

static int qpnp_lcdb_hw_init(struct qpnp_lcdb *lcdb)
{
	u8 val;
	int rc;

	/*
	 * Estado deixado pelo bootloader/OTP: se ja ligado, marca
	 * enabled e nao toca em nada (downstream). Nenhuma tensao e
	 * escrita no probe: so read-back.
	 */
	lcdb->lcdb_enabled = is_lcdb_enabled(lcdb);

	rc = qpnp_lcdb_get_voltage(lcdb, &lcdb->bst_voltage_mv, LCDB_BST);
	if (rc < 0)
		return rc;
	rc = qpnp_lcdb_read_timing(lcdb, LCDB_BST_VREG_OK_CTL_REG,
				   LCDB_BST_SS_CTL_REG,
				   &lcdb->bst_vreg_ok_dbc_us,
				   &lcdb->bst_soft_start_us);
	if (rc < 0)
		return rc;

	rc = qpnp_lcdb_get_voltage(lcdb, &lcdb->voltage_mv[LCDB_LDO],
				   LCDB_LDO);
	if (rc < 0)
		return rc;
	lcdb->prev_voltage_mv[LCDB_LDO] = lcdb->voltage_mv[LCDB_LDO];
	rc = qpnp_lcdb_read_timing(lcdb, LCDB_LDO_VREG_OK_CTL_REG,
				   LCDB_LDO_SOFT_START_CTL_REG,
				   &lcdb->vreg_ok_dbc_us[LCDB_LDO],
				   &lcdb->soft_start_us[LCDB_LDO]);
	if (rc < 0)
		return rc;

	rc = qpnp_lcdb_get_voltage(lcdb, &lcdb->voltage_mv[LCDB_NCP],
				   LCDB_NCP);
	if (rc < 0)
		return rc;
	lcdb->prev_voltage_mv[LCDB_NCP] = lcdb->voltage_mv[LCDB_NCP];
	rc = qpnp_lcdb_read_timing(lcdb, LCDB_NCP_VREG_OK_CTL_REG,
				   LCDB_NCP_SOFT_START_CTL_REG,
				   &lcdb->vreg_ok_dbc_us[LCDB_NCP],
				   &lcdb->soft_start_us[LCDB_NCP]);
	if (rc < 0)
		return rc;

	/*
	 * Faixa pedida pelo painel do A01: 4,6-6,0 V nos dois (overlay
	 * frag. 17). Read-back fora dela nao e "corrigido" aqui -- e
	 * sinal pra parar e investigar antes de habilitar o no.
	 */
	if (lcdb->voltage_mv[LCDB_LDO] < 4600 ||
	    lcdb->voltage_mv[LCDB_NCP] < 4600)
		dev_warn(lcdb->dev,
			 "read-back below panel range 4600-6000mV: ldo=%dmV ncp=%dmV (setpoint not changed)\n",
			 lcdb->voltage_mv[LCDB_LDO],
			 lcdb->voltage_mv[LCDB_NCP]);

	rc = qpnp_lcdb_regulator_register(lcdb, LCDB_LDO);
	if (rc < 0)
		return rc;
	rc = qpnp_lcdb_regulator_register(lcdb, LCDB_NCP);
	if (rc < 0)
		return rc;

	if (!lcdb->lcdb_enabled) {
		rc = qpnp_lcdb_read(lcdb, lcdb->base + LCDB_MODULE_RDY_REG,
				    &val, 1);
		if (rc < 0)
			return rc;
		if (!(val & MODULE_RDY_BIT)) {
			rc = qpnp_lcdb_masked_write(lcdb,
					lcdb->base + LCDB_MODULE_RDY_REG,
					MODULE_RDY_BIT, MODULE_RDY_BIT);
			if (rc < 0) {
				dev_err(lcdb->dev,
					"Failed to set MODULE RDY rc=%d\n", rc);
				return rc;
			}
		}
	}

	if (lcdb->sc_irq >= 0) {
		lcdb->sc_count = 0;
		lcdb->sc_module_enable_time = ktime_get();
		irq_set_status_flags(lcdb->sc_irq, IRQ_DISABLE_UNLAZY);
		rc = devm_request_threaded_irq(lcdb->dev, lcdb->sc_irq, NULL,
					       qpnp_lcdb_sc_irq_handler,
					       IRQF_ONESHOT,
					       "qpnp_lcdb_sc_irq", lcdb);
		if (rc < 0) {
			dev_err(lcdb->dev, "Unable to request sc(%d) irq rc=%d\n",
				lcdb->sc_irq, rc);
			return rc;
		}
	}

	return 0;
}

static int qpnp_lcdb_regulator_probe(struct platform_device *pdev)
{
	struct qpnp_lcdb *lcdb;
	int rc;

	if (!pdev->dev.of_node) {
		dev_err(&pdev->dev, "No nodes defined\n");
		return -ENODEV;
	}

	lcdb = devm_kzalloc(&pdev->dev, sizeof(*lcdb), GFP_KERNEL);
	if (!lcdb)
		return -ENOMEM;

	lcdb->dev = &pdev->dev;
	mutex_init(&lcdb->lcdb_mutex);

	rc = of_property_read_u32(pdev->dev.of_node, "reg", &lcdb->base);
	if (rc < 0) {
		dev_err(lcdb->dev, "Failed to find reg property rc=%d\n", rc);
		return rc;
	}

	lcdb->regmap = dev_get_regmap(pdev->dev.parent, NULL);
	if (!lcdb->regmap) {
		dev_err(lcdb->dev, "Failed to get the regmap handle\n");
		return -ENODEV;
	}

	rc = qpnp_lcdb_parse_dt(lcdb, pdev);
	if (rc < 0)
		goto out_put_nodes;

	rc = qpnp_lcdb_hw_init(lcdb);
	if (rc < 0) {
		dev_err(lcdb->dev, "Failed to initialize LCDB module rc=%d\n",
			rc);
		goto out_put_nodes;
	}

	platform_set_drvdata(pdev, lcdb);

	/* Mesmo formato do downstream: e a evidencia do setpoint. */
	dev_info(lcdb->dev,
		 "LCDB module successfully registered! lcdb_en=%d ldo_voltage=%dmV ncp_voltage=%dmV bst_voltage=%dmV\n",
		 lcdb->lcdb_enabled, lcdb->voltage_mv[LCDB_LDO],
		 lcdb->voltage_mv[LCDB_NCP], lcdb->bst_voltage_mv);

out_put_nodes:
	/*
	 * cfg.of_node ja pegou a referencia dele no regulator core;
	 * os nos so eram precisos durante o probe.
	 */
	of_node_put(lcdb->node[LCDB_LDO]);
	of_node_put(lcdb->node[LCDB_NCP]);
	lcdb->node[LCDB_LDO] = NULL;
	lcdb->node[LCDB_NCP] = NULL;

	return rc;
}

static int qpnp_lcdb_regulator_remove(struct platform_device *pdev)
{
	struct qpnp_lcdb *lcdb = platform_get_drvdata(pdev);
	int rc;

	/*
	 * Para o IRQ de SC antes de desligar: disable_irq espera
	 * um handler threaded em curso (que pode estar a caminho
	 * do lcdb_mutex), e depois disso ninguem religa o modulo
	 * por tras do remove. O devm libera IRQ/regulators depois
	 * daqui.
	 */
	if (lcdb->sc_irq >= 0)
		disable_irq(lcdb->sc_irq);

	mutex_lock(&lcdb->lcdb_mutex);
	lcdb->removed = true;
	/*
	 * Unbind desliga o hardware (lab/ibb nao ficam ligados sem
	 * driver), mesmo se quem ligou foi o bootloader e nenhum
	 * consumidor contou enable. Em falha, registra alto: o
	 * estado lcdb_enabled/force_pd_on reflete o que sobrou.
	 */
	rc = qpnp_lcdb_hw_disable(lcdb);
	if (rc < 0)
		dev_err(lcdb->dev,
			"Failed to disable LCDB on remove rc=%d (enabled=%d force_pd_on=%d)\n",
			rc, lcdb->lcdb_enabled, lcdb->force_pd_on);
	else
		lcdb->enable_count = 0;
	mutex_unlock(&lcdb->lcdb_mutex);

	return rc;
}

static const struct of_device_id qpnp_lcdb_match_table[] = {
	{ .compatible = "qcom,qpnp-lcdb-regulator" },
	{ }
};
MODULE_DEVICE_TABLE(of, qpnp_lcdb_match_table);

static struct platform_driver qpnp_lcdb_regulator_driver = {
	.driver = {
		.name = "qcom,qpnp-lcdb-regulator",
		.of_match_table = qpnp_lcdb_match_table,
	},
	.probe = qpnp_lcdb_regulator_probe,
	.remove = qpnp_lcdb_regulator_remove,
};
module_platform_driver(qpnp_lcdb_regulator_driver);

MODULE_DESCRIPTION("QPNP LCDB regulator driver (PMI632 profile)");
MODULE_LICENSE("GPL v2");
