// SPDX-License-Identifier: GPL-2.0-only
/*
 * Qualcomm LPG (Light Pulse Generator) PWM driver -- subconjunto PWM
 *
 * Copyright (c) 2018, The Linux Foundation. All rights reserved.
 *
 * Port do caminho sem SDAM/LUT/ramp do downstream 4.9
 * drivers/pwm/pwm-qti-lpg.c (1633 linhas) para a API pwm_ops da
 * ACK android13-5.10 (.apply/.get_state, sem ops legadas
 * .config/.enable/.disable/.set_output_type).
 *
 * Escopo (degrau 3.5, A01 SDM439): PM8953 (SID 1) pwms@bc00,
 * canal 0, backlight do painel via pwm-backlight, periodo stock
 * 100000 ns (10 kHz pedidos), saida no pm8953 gpio8. O mux do
 * gpio8 e' desconhecido (nenhum pinctrl state stock); este driver
 * nao mexe em gpio nenhum.
 *
 * Fora de escopo, de proposito: SDAM/PBS/LUT/ramp e o no'
 * pwms@b300 do PMI632 (LED RGB tri-led). Um no' qcom,pwm-lpg com
 * nvmem/LUT/filhos lpg@N falha o probe com -ENOTSUPP em vez de
 * registrar canais quebrados brigando com o tri-led futuro.
 *
 * Registradores e tabelas copiados do downstream, sem inventar
 * nenhum: 0x05 subtype, 0x41 size/clk, 0x42 prediv/exp,
 * 0x43 glitch, 0x44/0x45 value LSB/MSB, 0x46 enable/src,
 * 0x47 sync. O 0x40 (pattern config) so' e' escrito no caminho
 * ramp/LUT downstream, logo nao e' tocado aqui.
 */

#define pr_fmt(fmt) "%s: " fmt, __func__

#include <linux/bitops.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/kernel.h>
#include <linux/math64.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/platform_device.h>
#include <linux/pwm.h>
#include <linux/regmap.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/types.h>

#define REG_SIZE_PER_LPG	0x100

/* LPG module registers (downstream pwm-qti-lpg.c) */
#define REG_LPG_PERPH_SUBTYPE		0x05
#define REG_LPG_PWM_SIZE_CLK		0x41
#define REG_LPG_PWM_FREQ_PREDIV_CLK	0x42
#define REG_LPG_PWM_TYPE_CONFIG		0x43
#define REG_LPG_PWM_VALUE_LSB		0x44
#define REG_LPG_PWM_VALUE_MSB		0x45
#define REG_LPG_ENABLE_CONTROL		0x46
#define REG_LPG_PWM_SYNC		0x47

/* REG_LPG_PERPH_SUBTYPE */
#define SUBTYPE_PWM			0x0b
#define SUBTYPE_LPG_LITE		0x11

/* REG_LPG_PWM_SIZE_CLK */
#define LPG_PWM_SIZE_LPG_MASK		BIT(4)
#define LPG_PWM_SIZE_PWM_MASK		BIT(2)
#define LPG_PWM_SIZE_LPG_SHIFT		4
#define LPG_PWM_SIZE_PWM_SHIFT		2
#define LPG_PWM_CLK_FREQ_SEL_MASK	GENMASK(1, 0)

/* REG_LPG_PWM_FREQ_PREDIV_CLK */
#define LPG_PWM_FREQ_PREDIV_MASK	GENMASK(6, 5)
#define LPG_PWM_FREQ_PREDIV_SHIFT	5
#define LPG_PWM_FREQ_EXPONENT_MASK	GENMASK(2, 0)

/* REG_LPG_PWM_TYPE_CONFIG */
#define LPG_PWM_EN_GLITCH_REMOVAL_MASK	BIT(5)

/* REG_LPG_PWM_VALUE_LSB / MSB */
#define LPG_PWM_VALUE_LSB_MASK		GENMASK(7, 0)
#define LPG_PWM_VALUE_MSB_MASK		BIT(0)

/* REG_LPG_ENABLE_CONTROL */
#define LPG_EN_LPG_OUT_BIT		BIT(7)
#define LPG_PWM_SRC_SELECT_MASK		BIT(2)
#define LPG_PWM_SRC_SELECT_SHIFT	2
#define LPG_EN_RAMP_GEN_MASK		BIT(1)

/* REG_LPG_PWM_SYNC */
#define LPG_PWM_VALUE_SYNC		BIT(0)

/* src_sel: so' PWM_VALUE e' suportado neste port (LUT_PATTERN = 0) */
#define LPG_SRC_PWM_VALUE		1

#define NUM_PWM_SIZE			2
#define NUM_PWM_CLK			3
#define NUM_CLK_PREDIV			4
#define NUM_PWM_EXP			8

static const int pwm_size[NUM_PWM_SIZE] = { 6, 9 };
static const int clk_freq_hz[NUM_PWM_CLK] = { 1024, 32768, 19200000 };
static const int clk_prediv[NUM_CLK_PREDIV] = { 1, 3, 5, 6 };
static const int pwm_exponent[NUM_PWM_EXP] = { 0, 1, 2, 3, 4, 5, 6, 7 };

struct lpg_pwm_config {
	u32	pwm_size;
	u32	pwm_clk;
	u32	prediv;
	u32	clk_exp;
	u16	pwm_value;
	u64	best_period_ns;
};

struct qcom_lpg_chip;

struct qcom_lpg_channel {
	struct qcom_lpg_chip	*chip;
	struct lpg_pwm_config	pwm_config;
	/* Ultimo estado pedido aplicado com sucesso (cache do
	 * get_state). Nasce zerado: period/duty 0, disabled,
	 * polaridade normal -- mesmo que o ABL tenha deixado a
	 * saida ligada, o primeiro apply parte daqui e programa
	 * o hardware inteiro.
	 */
	struct pwm_state	state;
	u32			reg_base;
	u8			subtype;
};

struct qcom_lpg_chip {
	struct pwm_chip		pwm_chip;
	struct regmap		*regmap;
	struct device		*dev;
	struct qcom_lpg_channel	*lpgs;
	/* Serializa a sequencia inteira de um apply (config +
	 * enable) e o cache de estado; o downstream travava so'
	 * por acesso ao barramento.
	 */
	struct mutex		lock;
	u32			num_lpgs;
};

/* Helpers de barramento: chamador segura chip->lock. */

static int qcom_lpg_read(struct qcom_lpg_channel *lpg, u16 addr, u8 *val)
{
	unsigned int tmp;
	int rc;

	rc = regmap_read(lpg->chip->regmap, lpg->reg_base + addr, &tmp);
	if (rc < 0)
		dev_err(lpg->chip->dev, "read addr 0x%x failed, rc=%d\n",
			lpg->reg_base + addr, rc);
	else
		*val = (u8)tmp;

	return rc;
}

static int qcom_lpg_write(struct qcom_lpg_channel *lpg, u16 addr, u8 val)
{
	int rc;

	rc = regmap_write(lpg->chip->regmap, lpg->reg_base + addr, val);
	if (rc < 0)
		dev_err(lpg->chip->dev,
			"write addr 0x%x val 0x%x failed, rc=%d\n",
			lpg->reg_base + addr, val, rc);

	return rc;
}

static int qcom_lpg_masked_write(struct qcom_lpg_channel *lpg,
				 u16 addr, u8 mask, u8 val)
{
	int rc;

	rc = regmap_update_bits(lpg->chip->regmap, lpg->reg_base + addr,
				mask, val);
	if (rc < 0)
		dev_err(lpg->chip->dev,
			"update addr 0x%x val 0x%x mask 0x%x failed, rc=%d\n",
			lpg->reg_base + addr, val, mask, rc);

	return rc;
}

static struct qcom_lpg_channel *
pwm_dev_to_qcom_lpg(struct pwm_chip *pwm_chip, struct pwm_device *pwm)
{
	struct qcom_lpg_chip *chip = container_of(pwm_chip,
						  struct qcom_lpg_chip,
						  pwm_chip);

	if (pwm->hwpwm >= chip->num_lpgs) {
		dev_err(chip->dev, "hw index %u out of range [0-%u]\n",
			pwm->hwpwm, chip->num_lpgs - 1);
		return NULL;
	}

	return &chip->lpgs[pwm->hwpwm];
}

static int find_index_in_array(int member, const int array[], int length)
{
	int i;

	for (i = 0; i < length; i++) {
		if (member == array[i])
			return i;
	}

	return -EINVAL;
}

static int qcom_lpg_set_glitch_removal(struct qcom_lpg_channel *lpg, bool en)
{
	u8 val = en ? LPG_PWM_EN_GLITCH_REMOVAL_MASK : 0;

	return qcom_lpg_masked_write(lpg, REG_LPG_PWM_TYPE_CONFIG,
				     LPG_PWM_EN_GLITCH_REMOVAL_MASK, val);
}

/*
 * Programa size/clk, prediv/exp, value e sync, na ordem do
 * downstream (qpnp_lpg_set_pwm_config, ramo src_sel == PWM_VALUE).
 */
static int qcom_lpg_set_pwm_config(struct qcom_lpg_channel *lpg)
{
	int pwm_size_idx, pwm_clk_idx, prediv_idx, clk_exp_idx;
	u8 val, mask, shift;
	int rc;

	pwm_size_idx = find_index_in_array(lpg->pwm_config.pwm_size,
					   pwm_size, ARRAY_SIZE(pwm_size));
	pwm_clk_idx = find_index_in_array(lpg->pwm_config.pwm_clk,
					  clk_freq_hz,
					  ARRAY_SIZE(clk_freq_hz));
	prediv_idx = find_index_in_array(lpg->pwm_config.prediv,
					 clk_prediv,
					 ARRAY_SIZE(clk_prediv));
	clk_exp_idx = find_index_in_array(lpg->pwm_config.clk_exp,
					  pwm_exponent,
					  ARRAY_SIZE(pwm_exponent));
	if (pwm_size_idx < 0 || pwm_clk_idx < 0 ||
	    prediv_idx < 0 || clk_exp_idx < 0)
		return -EINVAL;

	/* pwm_clk_idx is 1 bit lower than the register value */
	pwm_clk_idx += 1;
	if (lpg->subtype == SUBTYPE_PWM) {
		shift = LPG_PWM_SIZE_PWM_SHIFT;
		mask = LPG_PWM_SIZE_PWM_MASK;
	} else {
		shift = LPG_PWM_SIZE_LPG_SHIFT;
		mask = LPG_PWM_SIZE_LPG_MASK;
	}

	val = (pwm_size_idx << shift) | pwm_clk_idx;
	mask |= LPG_PWM_CLK_FREQ_SEL_MASK;
	rc = qcom_lpg_masked_write(lpg, REG_LPG_PWM_SIZE_CLK, mask, val);
	if (rc < 0)
		return rc;

	val = (prediv_idx << LPG_PWM_FREQ_PREDIV_SHIFT) | clk_exp_idx;
	mask = LPG_PWM_FREQ_PREDIV_MASK | LPG_PWM_FREQ_EXPONENT_MASK;
	rc = qcom_lpg_masked_write(lpg, REG_LPG_PWM_FREQ_PREDIV_CLK,
				   mask, val);
	if (rc < 0)
		return rc;

	val = lpg->pwm_config.pwm_value & LPG_PWM_VALUE_LSB_MASK;
	rc = qcom_lpg_write(lpg, REG_LPG_PWM_VALUE_LSB, val);
	if (rc < 0)
		return rc;

	val = lpg->pwm_config.pwm_value >> 8;
	rc = qcom_lpg_masked_write(lpg, REG_LPG_PWM_VALUE_MSB,
				   LPG_PWM_VALUE_MSB_MASK, val);
	if (rc < 0)
		return rc;

	return qcom_lpg_write(lpg, REG_LPG_PWM_SYNC, LPG_PWM_VALUE_SYNC);
}

/*
 * Liga/desliga a saida com src = PWM_VALUE e ramp desligado
 * (qpnp_lpg_pwm_src_enable downstream, sem SDAM/LUT).
 */
static int qcom_lpg_set_output_enable(struct qcom_lpg_channel *lpg, bool en)
{
	u8 mask = LPG_PWM_SRC_SELECT_MASK | LPG_EN_LPG_OUT_BIT |
		  LPG_EN_RAMP_GEN_MASK;
	u8 val = LPG_SRC_PWM_VALUE << LPG_PWM_SRC_SELECT_SHIFT;

	if (en)
		val |= LPG_EN_LPG_OUT_BIT;

	return qcom_lpg_masked_write(lpg, REG_LPG_ENABLE_CONTROL, mask, val);
}

/*
 * Busca do downstream (__qpnp_lpg_calc_pwm_period):
 *
 *              (2^pwm_size) * (2^pwm_exp) * prediv * NSEC_PER_SEC
 * pwm_period = ---------------------------------------------------
 *                               clk_freq_hz
 *
 * Diferencas intencionais, sem mudar o resultado no periodo stock:
 * min_clk_delta_ns e' zerado a cada pwm_size (no downstream ele
 * vazava do size 6 pro 9 e configs[1] podia ficar sem inicializar)
 * e o delta e' calculado sem abs() sobre u64. Pra 100000 ns o
 * encaixe e' o mesmo: 19,2 MHz, prediv 1, exp 2, size 9,
 * best_period_ns = 106496 pela aritmetica inteira downstream
 * (NSEC_PER_SEC/19200000 trunca pra 52; o periodo real e'
 * ~106667 ns). Duty de 9 bits (0..511), nao 12.
 */
static void qcom_lpg_calc_pwm_period(u64 period_ns,
				     struct lpg_pwm_config *pwm_config)
{
	u64 min_pwm_period_delta = U64_MAX;
	int n, i, j, m;

	for (n = 0; n < ARRAY_SIZE(pwm_size); n++) {
		struct lpg_pwm_config config = { };
		u64 pwm_clk_period_ns = period_ns >> pwm_size[n];
		u64 min_clk_delta_ns = U64_MAX;
		u64 pwm_period_delta;

		for (i = ARRAY_SIZE(clk_freq_hz) - 1; i >= 0; i--) {
			for (j = 0; j < ARRAY_SIZE(clk_prediv); j++) {
				for (m = 0; m < ARRAY_SIZE(pwm_exponent);
				     m++) {
					u64 clk_period_ns, clk_delta_ns;

					clk_period_ns = (1ULL <<
						pwm_exponent[m]) *
						clk_prediv[j] *
						(NSEC_PER_SEC /
						 clk_freq_hz[i]);
					clk_delta_ns =
						pwm_clk_period_ns >
						clk_period_ns ?
						pwm_clk_period_ns -
						clk_period_ns :
						clk_period_ns -
						pwm_clk_period_ns;

					if (clk_delta_ns < min_clk_delta_ns) {
						min_clk_delta_ns =
							clk_delta_ns;
						config.pwm_clk =
							clk_freq_hz[i];
						config.prediv = clk_prediv[j];
						config.clk_exp =
							pwm_exponent[m];
						config.pwm_size = pwm_size[n];
						config.best_period_ns =
							clk_period_ns;
					}
				}
			}
		}

		config.best_period_ns *= 1 << pwm_size[n];
		if (min_clk_delta_ns > (U64_MAX >> pwm_size[n]))
			pwm_period_delta = U64_MAX;
		else
			pwm_period_delta = min_clk_delta_ns << pwm_size[n];
		if (pwm_period_delta < min_pwm_period_delta) {
			min_pwm_period_delta = pwm_period_delta;
			*pwm_config = config;
		}
	}

	/* Larger PWM size can achieve better resolution for PWM duty */
	for (n = ARRAY_SIZE(pwm_size) - 1; n > 0; n--) {
		int pwm_size_step;

		if (pwm_config->pwm_size >= pwm_size[n])
			break;
		pwm_size_step = pwm_size[n] - pwm_config->pwm_size;
		if (pwm_config->clk_exp >= pwm_size_step) {
			pwm_config->pwm_size = pwm_size[n];
			pwm_config->clk_exp -= pwm_size_step;
		}
	}
}

static void qcom_lpg_calc_pwm_duty(u64 period_ns, u64 duty_ns,
				   struct lpg_pwm_config *pwm_config)
{
	u64 pwm_value, max_pwm_value;

	/* Mesmo truncamento do downstream, sem overflow de duty<<size. */
	pwm_value = mul_u64_u32_div(duty_ns, 1 << pwm_config->pwm_size,
				    period_ns);
	max_pwm_value = (1 << pwm_config->pwm_size) - 1;
	if (pwm_value > max_pwm_value)
		pwm_value = max_pwm_value;
	pwm_config->pwm_value = (u16)pwm_value;
}

static int qcom_lpg_pwm_apply(struct pwm_chip *pwm_chip,
			      struct pwm_device *pwm,
			      const struct pwm_state *state)
{
	struct qcom_lpg_channel *lpg;
	int rc;

	/* Sem bit de inversao conhecido no downstream: nao inventar. */
	if (state->polarity != PWM_POLARITY_NORMAL)
		return -ENOTSUPP;
	if (state->output_type == PWM_OUTPUT_MODULATED)
		return -ENOTSUPP;
	if (!state->period || state->duty_cycle > state->period)
		return -EINVAL;

	lpg = pwm_dev_to_qcom_lpg(pwm_chip, pwm);
	if (!lpg)
		return -ENODEV;

	mutex_lock(&lpg->chip->lock);

	qcom_lpg_calc_pwm_period(state->period, &lpg->pwm_config);
	qcom_lpg_calc_pwm_duty(state->period, state->duty_cycle,
			       &lpg->pwm_config);
	dev_dbg(lpg->chip->dev,
		"ch%u period %llu duty %llu enabled %d: clk %uHz prediv %u exp %u size %u value %u best_period %lluns\n",
		pwm->hwpwm, state->period, state->duty_cycle,
		state->enabled, lpg->pwm_config.pwm_clk,
		lpg->pwm_config.prediv, lpg->pwm_config.clk_exp,
		lpg->pwm_config.pwm_size, lpg->pwm_config.pwm_value,
		lpg->pwm_config.best_period_ns);

	if (state->enabled) {
		/* Configura antes de ligar; glitch removal antes do
		 * enable, como no qpnp_lpg_pwm_enable downstream.
		 */
		rc = qcom_lpg_set_pwm_config(lpg);
		if (rc < 0)
			goto out;
		rc = qcom_lpg_set_glitch_removal(lpg, true);
		if (rc < 0)
			goto out;
		rc = qcom_lpg_set_output_enable(lpg, true);
	} else {
		/* Desliga a saida primeiro; config ainda e' gravada
		 * pra proxima ligacao partir do estado pedido.
		 * Glitch removal desligado depois, como no
		 * qpnp_lpg_pwm_disable downstream.
		 */
		rc = qcom_lpg_set_output_enable(lpg, false);
		if (rc < 0)
			goto out;
		rc = qcom_lpg_set_pwm_config(lpg);
		if (rc < 0)
			goto out;
		rc = qcom_lpg_set_glitch_removal(lpg, false);
	}
	if (rc < 0)
		goto out;

	/* Cache so' avanca com a sequencia inteira gravada. Em erro
	 * no meio, o hardware pode estar parcial e o get_state
	 * continua reportando o ultimo estado bom.
	 */
	lpg->state = *state;
	lpg->state.polarity = PWM_POLARITY_NORMAL;
	lpg->state.output_type = PWM_OUTPUT_FIXED;
out:
	mutex_unlock(&lpg->chip->lock);
	return rc;
}

static void qcom_lpg_pwm_get_state(struct pwm_chip *pwm_chip,
				   struct pwm_device *pwm,
				   struct pwm_state *state)
{
	struct qcom_lpg_channel *lpg;

	lpg = pwm_dev_to_qcom_lpg(pwm_chip, pwm);
	if (!lpg) {
		memset(state, 0, sizeof(*state));
		state->polarity = PWM_POLARITY_NORMAL;
		state->output_type = PWM_OUTPUT_FIXED;
		return;
	}

	mutex_lock(&lpg->chip->lock);
	*state = lpg->state;
	mutex_unlock(&lpg->chip->lock);
}

static int qcom_lpg_pwm_output_types_supported(struct pwm_chip *pwm_chip,
					       struct pwm_device *pwm)
{
	return PWM_OUTPUT_FIXED;
}

static const struct pwm_ops qcom_lpg_pwm_ops = {
	.apply = qcom_lpg_pwm_apply,
	.get_state = qcom_lpg_pwm_get_state,
	.get_output_type_supported = qcom_lpg_pwm_output_types_supported,
	.owner = THIS_MODULE,
};

/*
 * Este port nao implementa SDAM/PBS/LUT/ramp. Se o no' pede esse
 * caminho (ex.: PMI632 pwms@b300 do LED RGB), falhar limpo em vez
 * de registrar canais sem o caminho que o consumidor espera.
 */
static bool qcom_lpg_node_needs_lut(struct device *dev)
{
	struct device_node *np = dev->of_node;

	if (!np)
		return false;

	return of_property_present(np, "nvmem") ||
	       of_property_present(np, "nvmem-names") ||
	       of_property_present(np, "qcom,lut-patterns") ||
	       of_property_present(np, "qcom,lut-sdam-base") ||
	       of_property_present(np, "qcom,pbs-client") ||
	       of_get_address(np, 1, NULL, NULL) != NULL ||
	       of_get_available_child_count(np) > 0;
}

static int qcom_lpg_parse_dt(struct qcom_lpg_chip *chip)
{
	const __be32 *addr;
	u64 length = 0;
	u32 base;
	int i, rc;

	/* reg cru do filho SPMI (ex.: <0xbc00 0x100>), como no
	 * downstream: o regmap do pai endereca 0x0000-0xffff e o
	 * tamanho conta os canais (length / 0x100). reg sem
	 * tamanho (degrau 3) nao serve: length vem 0 e o probe
	 * falha aqui em vez de ler addr[1] inexistente.
	 */
	addr = of_get_address(chip->dev->of_node, 0, &length, NULL);
	if (!addr || !length) {
		dev_err(chip->dev,
			"reg sem endereco/tamanho (esperado ex. <0xbc00 0x100>)\n");
		return -EINVAL;
	}
	if (length % REG_SIZE_PER_LPG) {
		dev_err(chip->dev,
			"reg length 0x%llx nao e' multiplo de 0x%x\n",
			length, REG_SIZE_PER_LPG);
		return -EINVAL;
	}

	base = be32_to_cpu(addr[0]);
	chip->num_lpgs = length / REG_SIZE_PER_LPG;
	/* Nao-devm de proposito: ver qcom_lpg_remove(). */
	chip->lpgs = kcalloc(chip->num_lpgs, sizeof(*chip->lpgs),
			     GFP_KERNEL);
	if (!chip->lpgs)
		return -ENOMEM;

	mutex_lock(&chip->lock);
	for (i = 0; i < chip->num_lpgs; i++) {
		struct qcom_lpg_channel *lpg = &chip->lpgs[i];
		u8 enable = 0;

		lpg->chip = chip;
		lpg->reg_base = base + i * REG_SIZE_PER_LPG;
		lpg->state.polarity = PWM_POLARITY_NORMAL;
		lpg->state.output_type = PWM_OUTPUT_FIXED;

		rc = qcom_lpg_read(lpg, REG_LPG_PERPH_SUBTYPE,
				   &lpg->subtype);
		if (rc < 0) {
			dev_err(chip->dev, "read subtype ch%d failed, rc=%d\n",
				i, rc);
			mutex_unlock(&chip->lock);
			return rc;
		}

		/* So' leitura, pra log de bring-up: saber se o ABL
		 * deixou a saida ligada. Nao adota nem altera esse
		 * estado; o cache nasce disabled.
		 */
		rc = qcom_lpg_read(lpg, REG_LPG_ENABLE_CONTROL, &enable);
		if (rc < 0) {
			mutex_unlock(&chip->lock);
			return rc;
		}
		dev_info(chip->dev,
			 "ch%d base 0x%x subtype 0x%02x enable-ctrl 0x%02x (saida %s no probe)\n",
			 i, lpg->reg_base, lpg->subtype, enable,
			 enable & LPG_EN_LPG_OUT_BIT ? "ligada" : "desligada");
		if (lpg->subtype != SUBTYPE_PWM &&
		    lpg->subtype != SUBTYPE_LPG_LITE)
			dev_warn(chip->dev,
				 "ch%d subtype 0x%02x desconhecido; usando bit de size do LPG como o downstream\n",
				 i, lpg->subtype);
	}
	mutex_unlock(&chip->lock);

	return 0;
}

static int qcom_lpg_probe(struct platform_device *pdev)
{
	struct qcom_lpg_chip *chip;
	int rc;

	if (qcom_lpg_node_needs_lut(&pdev->dev)) {
		dev_err(&pdev->dev,
			"no' com SDAM/LUT/ramp nao suportado neste port (ex. PMI632 b300/RGB); nao registrando canais\n");
		return -ENOTSUPP;
	}

	/*
	 * Nao-devm de proposito: se o remove falhar com -EBUSY
	 * (consumidor ainda segurando um canal), o pwm_chip
	 * continua registrado e as ops alcancaveis; liberar
	 * chip/lpgs/mutex via devm nesse caminho seria UAF.
	 * Quem libera e' o remove com sucesso ou os erros abaixo.
	 */
	chip = kzalloc(sizeof(*chip), GFP_KERNEL);
	if (!chip)
		return -ENOMEM;

	chip->dev = &pdev->dev;
	chip->regmap = dev_get_regmap(chip->dev->parent, NULL);
	if (!chip->regmap) {
		dev_err(chip->dev, "getting parent SPMI regmap failed\n");
		kfree(chip);
		return -ENODEV;
	}

	mutex_init(&chip->lock);
	rc = qcom_lpg_parse_dt(chip);
	if (rc < 0) {
		dev_err(chip->dev, "devicetree parsing failed, rc=%d\n", rc);
		mutex_destroy(&chip->lock);
		kfree(chip->lpgs);
		kfree(chip);
		return rc;
	}

	platform_set_drvdata(pdev, chip);
	chip->pwm_chip.dev = chip->dev;
	chip->pwm_chip.base = -1;
	chip->pwm_chip.npwm = chip->num_lpgs;
	chip->pwm_chip.ops = &qcom_lpg_pwm_ops;
	/* of_pwm_n_cells nao e' setado: o core assume 2
	 * (canal, periodo ns) e usa of_pwm_simple_xlate, que casa
	 * com #pwm-cells = <2> e pwms = <&pm8953_pwm 0 100000>.
	 */

	rc = pwmchip_add(&chip->pwm_chip);
	if (rc < 0) {
		dev_err(chip->dev, "add pwmchip failed, rc=%d\n", rc);
		mutex_destroy(&chip->lock);
		kfree(chip->lpgs);
		kfree(chip);
		return rc;
	}

	return 0;
}

static int qcom_lpg_remove(struct platform_device *pdev)
{
	struct qcom_lpg_chip *chip = platform_get_drvdata(pdev);
	int i, rc, rc_off = 0;

	rc = pwmchip_remove(&chip->pwm_chip);
	if (rc < 0) {
		/*
		 * -EBUSY: um consumidor ainda segura um canal e o
		 * chip continua registrado com as ops alcancaveis.
		 * Nao destruir o mutex nem liberar chip/lpgs
		 * (vazamento deliberado e limitado, chip nao-devm):
		 * a saida segue sob controle do consumidor em vez
		 * de virar UAF. Um rebind criaria um segundo chip
		 * pro mesmo HW -- nao fazer unbind/rebind com o
		 * backlight segurando o canal.
		 */
		dev_err(chip->dev,
			"remove pwmchip failed, rc=%d; mantendo chip/mutex vivos\n",
			rc);
		return rc;
	}

	/* Sem consumidor: desliga as saidas antes de liberar. */
	mutex_lock(&chip->lock);
	for (i = 0; i < chip->num_lpgs; i++) {
		struct qcom_lpg_channel *lpg = &chip->lpgs[i];

		rc = qcom_lpg_set_output_enable(lpg, false);
		if (rc < 0) {
			dev_err(chip->dev,
				"ch%d disable on remove failed, rc=%d\n",
				i, rc);
			if (!rc_off)
				rc_off = rc;
		} else {
			lpg->state.enabled = false;
		}
	}
	mutex_unlock(&chip->lock);

	mutex_destroy(&chip->lock);
	kfree(chip->lpgs);
	kfree(chip);
	return rc_off;
}

static const struct of_device_id qcom_lpg_of_match[] = {
	{ .compatible = "qcom,pwm-lpg" },
	{ }
};
MODULE_DEVICE_TABLE(of, qcom_lpg_of_match);

static struct platform_driver qcom_lpg_driver = {
	.driver = {
		.name = "qcom-pwm-lpg",
		.of_match_table = of_match_ptr(qcom_lpg_of_match),
	},
	.probe = qcom_lpg_probe,
	.remove = qcom_lpg_remove,
};
module_platform_driver(qcom_lpg_driver);

MODULE_DESCRIPTION("Qualcomm LPG PWM driver (sem SDAM/LUT)");
MODULE_LICENSE("GPL v2");
MODULE_ALIAS("platform:qcom-pwm-lpg");
