// SPDX-License-Identifier: GPL-2.0-only
/*
 * Degrau 3.5 — compilado na VM, NÃO TESTADO EM APARELHO.
 * Destino proposto: drivers/gpu/drm/msm/dsi/pll/dsi_pll_12nm.c na ACK 5.10.
 * Transcrição do downstream 4.9 (Galaxy A01 / SDM439):
 *   drivers/clk/msm/mdss/mdss-dsi-pll-12nm.c      (árvore, limites)
 *   drivers/clk/msm/mdss/mdss-dsi-pll-12nm-util.c (calc/commit/lock)
 *   drivers/clk/msm/mdss/mdss-dsi-pll-12nm.h      (offsets, param)
 * Ver RELATORIO.md ao lado pra fórmulas, contas dos 17 painéis e riscos.
 *
 * Árvore (downstream mdss-dsi-pll-12nm.c:29-83):
 *   xo 19.2MHz -> VCO [1.0, 2.0] GHz
 *   byte  = VCO / post_div / 4    post_div em {1,2,4,8,16,32}
 *   pixel = VCO / gp_div / pixel_div
 *           gp_div em {1,2,4,8,16,32}, pixel_div em 1..128
 * Provider: byte = índice 0, pixel = índice 1 (convenção ACK 28/10nm).
 *
 * Diferença deliberada pros PLLs existentes: mux/div NÃO escrevem HW.
 * Downstream só guarda parâmetro no set_rate/mux/div e programa tudo no
 * vco_prepare (util.c:28-42,68-82,128-142,770-790,924-931). post_div nem
 * registrador de mux tem: é codificado em vco_cntrl+cpbias (util.c:460-518).
 */

#include <linux/clk.h>
#include <linux/clk-provider.h>
#include <linux/iopoll.h>

#include "dsi_pll.h"

/* TODO(integrador): conferir includes/DBG/msm_ioremap contra a árvore. */

#define DSI_BYTE_PLL_CLK	0
#define DSI_PIXEL_PLL_CLK	1
#define NUM_PROVIDED_CLKS	2

#define VCO_REF_CLK_RATE	19200000UL
#define VCO_MIN_RATE		1000000000UL	/* downstream pll12.c:116 */
#define VCO_MAX_RATE		2000000000UL	/* downstream pll12.c:117 */

/* Offsets: downstream mdss-dsi-pll-12nm.h:16-60 (base = dsi_pll = dsi_phy) */
#define DSIPHY_PLL_POWERUP_CTRL			0x034
#define DSIPHY_PLL_PROP_CHRG_PUMP_CTRL		0x038
#define DSIPHY_PLL_INTEG_CHRG_PUMP_CTRL		0x03c
#define DSIPHY_PLL_ANA_TST_LOCK_ST_OVR_CTRL	0x044
#define DSIPHY_PLL_VCO_CTRL			0x048
#define DSIPHY_PLL_GMP_CTRL_DIG_TST		0x04c
#define DSIPHY_PLL_PHA_ERR_CTRL_0		0x050
#define DSIPHY_PLL_LOCK_FILTER			0x054
#define DSIPHY_PLL_UNLOCK_FILTER		0x058
#define DSIPHY_PLL_INPUT_DIV_PLL_OVR		0x05c
#define DSIPHY_PLL_LOOP_DIV_RATIO_0		0x060
#define DSIPHY_PLL_INPUT_LOOP_DIV_RAT_CTRL	0x064
#define DSIPHY_PLL_PRO_DLY_RELOCK		0x06c
#define DSIPHY_PLL_CHAR_PUMP_BIAS_CTRL		0x070
#define DSIPHY_PLL_LOCK_DET_MODE_SEL		0x074
#define DSIPHY_PLL_ANA_PROG_CTRL		0x07c
#define DSIPHY_HS_FREQ_RAN_SEL			0x110
#define DSIPHY_SLEWRATE_FSM_OVR_CTRL		0x280
#define DSIPHY_SLEWRATE_DDL_LOOP_CTRL		0x28c
#define DSIPHY_SLEWRATE_DDL_CYC_FRQ_ADJ_0	0x290
#define DSIPHY_PLL_PHA_ERR_CTRL_1		0x2e4
#define DSIPHY_PLL_LOOP_DIV_RATIO_1		0x2e8
#define DSIPHY_SLEWRATE_DDL_CYC_FRQ_ADJ_1	0x328
#define DSIPHY_SSC10				0x360
#define DSIPHY_SSC11				0x364
#define DSIPHY_SSC12				0x368
#define DSIPHY_SSC13				0x36c
#define DSIPHY_SSC14				0x370
#define DSIPHY_SSC15				0x374
#define DSIPHY_SSC0				0x394
#define DSIPHY_SSC1				0x398
#define DSIPHY_SSC2				0x39c
#define DSIPHY_SSC3				0x3a0
#define DSIPHY_SSC4				0x3a4
#define DSIPHY_SSC5				0x3a8
#define DSIPHY_SSC6				0x3ac
#define DSIPHY_SSC7				0x3b0
#define DSIPHY_SSC8				0x3b4
#define DSIPHY_SSC9				0x3b8	/* pixel_div - 1 em [6:0] */
#define DSIPHY_STAT0				0x3e0
#define DSIPHY_CTRL0				0x3e8
#define DSIPHY_SYS_CTRL				0x3f0
#define DSIPHY_PLL_CTRL				0x3f8	/* gp_sel em [7:5] */

/* struct dsi_pll_param downstream (pll12.h:62-85), sem os campos mortos */
struct dsi_pll_12nm_param {
	u32 hsfreqrange;
	u32 vco_cntrl;
	u32 osc_freq_target;
	u32 m_div;
	u32 prop_cntrl;
	u32 int_cntrl;
	u32 gmp_cntrl;
	u32 cpbias_cntrl;
	u32 gp_div_mux;		/* sel 0..5 */
	u32 post_div_mux;	/* sel 0..5 */
	u32 pixel_divhf;	/* pixel_div - 1 */
	u32 fsm_ovr_ctrl;
	/* ssc */
	u32 mpll_ssc_peak_i;
	u32 mpll_stepsize_i;
	u32 mpll_mint_i;
	u32 mpll_frac_den;
	u32 mpll_frac_quot_i;
	u32 mpll_frac_rem;
};

struct dsi_pll_12nm {
	struct msm_dsi_pll base;
	int id;
	struct platform_device *pdev;
	void __iomem *mmio;

	struct dsi_pll_12nm_param param;
	unsigned long vco_current_rate;	/* taxa PEDIDA (não quantizada) */
	unsigned long vco_cached_rate;
	bool ssc_en;
	u32 ssc_freq;
	u32 ssc_ppm;

	struct clk_hw byte_hw;
	struct clk_hw pixel_hw;
	struct clk_hw_onecell_data *hw_data;
};

#define to_pll_12nm(x) container_of(x, struct dsi_pll_12nm, base)
#define byte_hw_to_pll_12nm(x) container_of(x, struct dsi_pll_12nm, byte_hw)
#define pixel_hw_to_pll_12nm(x) container_of(x, struct dsi_pll_12nm, pixel_hw)

/* ---- calc: transcrição de mdss-dsi-pll-12nm-util.c:328-649 ---- */

/*
 * hsfreqrange por bitclk (Mbps, = 2*target_freq/1e6), util.c:328-458.
 * Tabela não-derivável (ex.: 325-350 -> 0x25): transcrita faixa a faixa.
 * Abaixo de 80 e a partir de 2500 cai no else -> 0x49.
 */
static const struct { u32 min_mbps; u32 val; } hsfreq_tbl[] = {
	{ 80, 0x00 }, { 90, 0x10 }, { 100, 0x20 }, { 110, 0x30 },
	{ 120, 0x01 }, { 130, 0x11 }, { 140, 0x21 }, { 150, 0x31 },
	{ 160, 0x02 }, { 170, 0x12 }, { 180, 0x22 }, { 190, 0x32 },
	{ 205, 0x03 }, { 220, 0x13 }, { 235, 0x23 }, { 250, 0x33 },
	{ 275, 0x04 }, { 300, 0x14 }, { 325, 0x25 }, { 350, 0x35 },
	{ 400, 0x05 }, { 450, 0x16 }, { 500, 0x26 }, { 550, 0x37 },
	{ 600, 0x07 }, { 650, 0x18 }, { 700, 0x28 }, { 750, 0x39 },
	{ 800, 0x09 }, { 850, 0x19 }, { 900, 0x29 }, { 950, 0x3a },
	{ 1000, 0x0a }, { 1050, 0x1a }, { 1100, 0x2a }, { 1150, 0x3b },
	{ 1200, 0x0b }, { 1250, 0x1b }, { 1300, 0x2b }, { 1350, 0x3c },
	{ 1400, 0x0c }, { 1450, 0x1c }, { 1500, 0x2c }, { 1550, 0x3d },
	{ 1600, 0x0d }, { 1650, 0x1d }, { 1700, 0x2e }, { 1750, 0x3e },
	{ 1800, 0x0e }, { 1850, 0x1e }, { 1900, 0x2f }, { 1950, 0x3f },
	{ 2000, 0x0f }, { 2050, 0x40 }, { 2100, 0x41 }, { 2150, 0x42 },
	{ 2200, 0x43 }, { 2250, 0x44 }, { 2300, 0x45 }, { 2350, 0x46 },
	{ 2400, 0x47 }, { 2450, 0x48 },
};

static u32 get_hsfreqrange(u64 target_freq)
{
	u64 bitclk_mhz = div_u64(target_freq * 2, 1000000);
	int i;

	if (bitclk_mhz >= 2500)
		return 0x49;
	for (i = ARRAY_SIZE(hsfreq_tbl) - 1; i >= 0; i--)
		if (bitclk_mhz >= hsfreq_tbl[i].min_mbps)
			return hsfreq_tbl[i].val;
	return 0x49;
}

/* util.c:460-518 */
static void get_pll_vco_cntrl(u64 target_freq, u32 post_div_mux,
			      u32 *vco_cntrl, u32 *cpbias_cntrl)
{
	u64 target_mhz = div_u64(target_freq, 1000000);
	u32 p_div = BIT(post_div_mux);

	if (p_div == 1)		{ *vco_cntrl = 0x00; *cpbias_cntrl = 0; }
	else if (p_div == 2)	{ *vco_cntrl = 0x30; *cpbias_cntrl = 1; }
	else if (p_div == 4)	{ *vco_cntrl = 0x10; *cpbias_cntrl = 0; }
	else if (p_div == 8)	{ *vco_cntrl = 0x20; *cpbias_cntrl = 0; }
	else if (p_div == 16)	{ *vco_cntrl = 0x30; *cpbias_cntrl = 0; }
	else			{ *vco_cntrl = 0x00; *cpbias_cntrl = 1; }

	if (target_mhz <= 1250 && target_mhz >= 1092)
		*vco_cntrl |= 2;
	else if (target_mhz < 1092 && target_mhz >= 950)
		*vco_cntrl |= 3;
	else if (target_mhz < 950 && target_mhz >= 712)
		*vco_cntrl |= 1;
	else if (target_mhz < 712 && target_mhz >= 546)
		*vco_cntrl |= 2;
	else if (target_mhz < 546 && target_mhz >= 475)
		*vco_cntrl |= 3;
	else if (target_mhz < 475 && target_mhz >= 356)
		*vco_cntrl |= 1;
	else if (target_mhz < 356 && target_mhz >= 273)
		*vco_cntrl |= 2;
	else if (target_mhz < 273 && target_mhz >= 237)
		*vco_cntrl |= 3;
	else if (target_mhz < 237 && target_mhz >= 178)
		*vco_cntrl |= 1;
	else if (target_mhz < 178 && target_mhz >= 136)
		*vco_cntrl |= 2;
	else if (target_mhz < 136 && target_mhz >= 118)
		*vco_cntrl |= 3;
	else if (target_mhz < 118 && target_mhz >= 89)
		*vco_cntrl |= 1;
	else if (target_mhz < 89 && target_mhz >= 68)
		*vco_cntrl |= 2;
	else if (target_mhz < 68 && target_mhz >= 57)
		*vco_cntrl |= 3;
	else if (target_mhz < 57 && target_mhz >= 44)
		*vco_cntrl |= 1;
	else
		*vco_cntrl |= 2;
}

/* util.c:520-530 */
static u32 get_osc_freq_target(u64 target_freq)
{
	u64 target_mhz = div_u64(target_freq, 1000000);

	if (target_mhz <= 1000)
		return 1315;
	else if (target_mhz <= 1500)
		return 1839;
	return 0;
}

/* util.c:532-535: floor; VCO real = ref*m_div/4, passo 4.8 MHz */
static u32 get_m_div(u64 vco_rate)
{
	return div_u64(vco_rate * 4, VCO_REF_CLK_RATE);
}

/* util.c:537-545 */
static u32 get_fsm_ovr_ctrl(u64 target_freq)
{
	u64 bitclk_mhz = div_u64(target_freq * 2, 1000000);

	if (bitclk_mhz > 1500 && bitclk_mhz <= 2500)
		return 0;
	return BIT(6);
}

/*
 * util.c:547-565. ATENÇÃO: usa vco_current_rate PEDIDA, não quantizada.
 * Não "corrigir" pra taxa real: hlt_cd_jd9365d cai na fronteira
 * target=356 MHz e mudaria vco_cntrl (ver RELATORIO.md seção 3.3).
 */
static void pll_12nm_calc_reg(struct dsi_pll_12nm *pll)
{
	struct dsi_pll_12nm_param *param = &pll->param;
	u64 target_freq = div_u64(pll->vco_current_rate,
				  BIT(param->post_div_mux));

	param->hsfreqrange = get_hsfreqrange(target_freq);
	get_pll_vco_cntrl(target_freq, param->post_div_mux,
			  &param->vco_cntrl, &param->cpbias_cntrl);
	param->osc_freq_target = get_osc_freq_target(target_freq);
	param->m_div = get_m_div(pll->vco_current_rate);
	param->fsm_ovr_ctrl = get_fsm_ovr_ctrl(target_freq);
	param->prop_cntrl = 0x05;
	param->int_cntrl = 0x00;
	param->gmp_cntrl = 0x1;
}

/* util.c:567-649 (SSC) */
static u32 get_multi_intX100(u64 vco_rate, u32 *rem)
{
	u32 reminder;
	u64 temp;
	const u32 ref = VCO_REF_CLK_RATE, quarterX100 = 25;

	temp = div_u64_rem(vco_rate, ref, &reminder);
	temp *= 100;
	if (reminder < ref / 4) {
		*rem = reminder;
		return temp;
	} else if (reminder < ref / 2) {
		*rem = reminder - ref / 4;
		return temp + quarterX100;
	} else if (reminder < (3 * ref) / 4) {
		*rem = reminder - ref / 2;
		return temp + quarterX100 * 2;
	}
	*rem = reminder - (3 * ref) / 4;
	return temp + quarterX100 * 3;
}

static u32 calc_gcd(u32 a, u32 b)
{
	return b ? calc_gcd(b, a % b) : a;
}

static void pll_12nm_calc_ssc(struct dsi_pll_12nm *pll)
{
	struct dsi_pll_12nm_param *param = &pll->param;
	u64 multi_intX100, temp;
	u32 rem1, rem2;
	const u64 power_2_17 = 131072, power_2_10 = 1024;
	const u32 ref = VCO_REF_CLK_RATE;

	multi_intX100 = get_multi_intX100(pll->vco_current_rate, &rem1);

	temp = multi_intX100 * pll->ssc_ppm * power_2_17;
	temp = div_u64(temp, 100);
	param->mpll_ssc_peak_i = div_u64(temp, 1000000);

	param->mpll_stepsize_i = div_u64((u64)param->mpll_ssc_peak_i *
					 pll->ssc_freq * power_2_10, ref);
	param->mpll_mint_i = div_u64(multi_intX100 * 4, 100) - 32;
	param->mpll_frac_den = ref / calc_gcd(pll->vco_current_rate, ref);

	temp = (u64)rem1 * power_2_17;
	param->mpll_frac_quot_i = div_u64_rem(temp, ref, &rem2);
	param->mpll_frac_rem = div_u64((u64)rem2 * param->mpll_frac_den, ref);
}

/* ---- commit: util.c:651-768, mesma ordem ---- */

static void pll_12nm_commit_ssc(struct dsi_pll_12nm *pll)
{
	void __iomem *base = pll->mmio;
	struct dsi_pll_12nm_param *p = &pll->param;

	pll_write(base + DSIPHY_SSC0, 0x27);
	pll_write(base + DSIPHY_SSC7, p->mpll_mint_i & 0xff);
	pll_write(base + DSIPHY_SSC8, (p->mpll_mint_i & 0xff00) >> 8);
	pll_write(base + DSIPHY_SSC1, p->mpll_ssc_peak_i & 0xff);
	pll_write(base + DSIPHY_SSC2, (p->mpll_ssc_peak_i & 0xff00) >> 8);
	pll_write(base + DSIPHY_SSC3, (p->mpll_ssc_peak_i & 0xf0000) >> 16);
	pll_write(base + DSIPHY_SSC4, p->mpll_stepsize_i & 0xff);
	pll_write(base + DSIPHY_SSC5, (p->mpll_stepsize_i & 0xff00) >> 8);
	pll_write(base + DSIPHY_SSC6, (p->mpll_stepsize_i & 0x1f0000) >> 16);
	pll_write(base + DSIPHY_SSC10, p->mpll_frac_quot_i & 0xff);
	pll_write(base + DSIPHY_SSC11, (p->mpll_frac_quot_i & 0xff00) >> 8);
	pll_write(base + DSIPHY_SSC12, p->mpll_frac_rem & 0xff);
	pll_write(base + DSIPHY_SSC13, (p->mpll_frac_rem & 0xff00) >> 8);
	pll_write(base + DSIPHY_SSC14, p->mpll_frac_den & 0xff);
	pll_write(base + DSIPHY_SSC15, (p->mpll_frac_den & 0xff00) >> 8);
}

static void pll_12nm_commit(struct dsi_pll_12nm *pll)
{
	void __iomem *base = pll->mmio;
	struct dsi_pll_12nm_param *p = &pll->param;

	pll_write(base + DSIPHY_CTRL0, 0x01);
	pll_write(base + DSIPHY_PLL_CTRL, 0x05);
	pll_write(base + DSIPHY_SLEWRATE_DDL_LOOP_CTRL, 0x01);
	pll_write(base + DSIPHY_HS_FREQ_RAN_SEL,
		  (p->hsfreqrange & 0x7f) | BIT(7));
	pll_write(base + DSIPHY_PLL_VCO_CTRL, (p->vco_cntrl & 0x3f) | BIT(6));
	pll_write(base + DSIPHY_SLEWRATE_DDL_CYC_FRQ_ADJ_0,
		  p->osc_freq_target & 0x7f);
	pll_write(base + DSIPHY_SLEWRATE_DDL_CYC_FRQ_ADJ_1,
		  (p->osc_freq_target & 0xf80) >> 7);
	pll_write(base + DSIPHY_PLL_INPUT_LOOP_DIV_RAT_CTRL, 0x30);
	pll_write(base + DSIPHY_PLL_LOOP_DIV_RATIO_0, p->m_div & 0x3f);
	pll_write(base + DSIPHY_PLL_LOOP_DIV_RATIO_1, (p->m_div & 0xfc0) >> 6);
	pll_write(base + DSIPHY_PLL_INPUT_DIV_PLL_OVR, 0x60);
	pll_write(base + DSIPHY_PLL_PROP_CHRG_PUMP_CTRL, p->prop_cntrl & 0x3f);
	pll_write(base + DSIPHY_PLL_INTEG_CHRG_PUMP_CTRL, p->int_cntrl & 0x3f);
	pll_write(base + DSIPHY_PLL_GMP_CTRL_DIG_TST, (p->gmp_cntrl & 0x3) << 4);
	pll_write(base + DSIPHY_PLL_CHAR_PUMP_BIAS_CTRL,
		  ((p->cpbias_cntrl & 0x1) << 6) | BIT(4));
	pll_write(base + DSIPHY_PLL_CTRL, ((p->gp_div_mux & 0x7) << 5) | 0x5);
	pll_write(base + DSIPHY_SSC9, p->pixel_divhf & 0x7f);
	pll_write(base + DSIPHY_PLL_ANA_PROG_CTRL, 0x03);
	pll_write(base + DSIPHY_PLL_ANA_TST_LOCK_ST_OVR_CTRL, 0x50);
	pll_write(base + DSIPHY_SLEWRATE_FSM_OVR_CTRL, p->fsm_ovr_ctrl);
	pll_write(base + DSIPHY_PLL_PHA_ERR_CTRL_0, 0x01);
	pll_write(base + DSIPHY_PLL_PHA_ERR_CTRL_1, 0x00);
	pll_write(base + DSIPHY_PLL_LOCK_FILTER, 0xff);
	pll_write(base + DSIPHY_PLL_UNLOCK_FILTER, 0x03);
	pll_write(base + DSIPHY_PLL_PRO_DLY_RELOCK, 0x0c);
	pll_write(base + DSIPHY_PLL_LOCK_DET_MODE_SEL, 0x02);

	if (pll->ssc_en)
		pll_12nm_commit_ssc(pll);

	wmb();
}

/* ---- lock / enable / relock / disable: util.c:168-326 ---- */

static bool pll_12nm_is_locked(struct dsi_pll_12nm *pll)
{
	u32 status;

	/* util.c:175-180: poll STAT0 BIT(1), passo 15, timeout 1000us */
	return !readl_poll_timeout_atomic(pll->mmio + DSIPHY_STAT0, status,
					  status & BIT(1), 15, 1000);
}

static int pll_12nm_enable_seq(struct msm_dsi_pll *base_pll)
{
	struct dsi_pll_12nm *pll = to_pll_12nm(base_pll);
	void __iomem *mmio = pll->mmio;

	pll_write(mmio + DSIPHY_SYS_CTRL, 0x49);
	wmb();
	udelay(5);
	pll_write(mmio + DSIPHY_SYS_CTRL, 0xc9);
	wmb();
	udelay(50);

	if (!pll_12nm_is_locked(pll)) {
		DRM_DEV_ERROR(&pll->pdev->dev, "DSI PLL%d lock failed\n",
			      pll->id);
		return -EINVAL;
	}
	return 0;
}

/* util.c:254-288: PHY já ligada (cont-splash/LP11/ULPS) */
static int pll_12nm_relock(struct dsi_pll_12nm *pll)
{
	void __iomem *mmio = pll->mmio;
	u32 data;

	data = pll_read(mmio + DSIPHY_PLL_POWERUP_CTRL);
	data &= ~BIT(1);
	data |= 0x1;
	pll_write(mmio + DSIPHY_PLL_POWERUP_CTRL, data);
	ndelay(500);
	pll_write(mmio + DSIPHY_SYS_CTRL, 0x49);
	wmb();
	udelay(5);
	pll_write(mmio + DSIPHY_SYS_CTRL, 0xc9);
	wmb();
	udelay(50);

	if (!pll_12nm_is_locked(pll))
		return -EINVAL;
	ndelay(50);

	data = pll_read(mmio + DSIPHY_PLL_CTRL);
	data |= 0x01;
	pll_write(mmio + DSIPHY_PLL_CTRL, data);
	ndelay(500);
	wmb();
	pll->base.pll_on = true;
	return 0;
}

/* util.c:290-326 */
static void pll_12nm_disable_seq(struct msm_dsi_pll *base_pll)
{
	struct dsi_pll_12nm *pll = to_pll_12nm(base_pll);
	void __iomem *mmio = pll->mmio;
	u32 data;

	data = pll_read(mmio + DSIPHY_SSC0);
	data &= ~BIT(6);	/* GP_CLK_EN off */
	pll_write(mmio + DSIPHY_SSC0, data);
	ndelay(500);

	data = pll_read(mmio + DSIPHY_PLL_CTRL);
	data &= ~0x03;		/* CLK_SEL off */
	pll_write(mmio + DSIPHY_PLL_CTRL, data);
	ndelay(500);

	data = pll_read(mmio + DSIPHY_PLL_POWERUP_CTRL);
	data &= ~0x1;
	data |= BIT(1);
	pll_write(mmio + DSIPHY_PLL_POWERUP_CTRL, data);
	ndelay(500);
	wmb();
}

/* ---- clk_hw ops ---- */

/*
 * VCO: round = clamp sem quantizar (util.c:831-842, helper ACK
 * dsi_pll.c:51-62). set_rate só guarda (util.c:770-790).
 * prepare programa+trava (util.c:872-941); enable = GP_CLK_EN
 * (util.c:957-979); unprepare = disable completo (util.c:943-955).
 * TODO(integrador): garantir iface/GDSC ligados antes do prepare
 * (downstream liga recursos em util.c:891-896; na ACK quem liga é a PHY).
 */
static int dsi_pll_12nm_vco_set_rate(struct clk_hw *hw, unsigned long rate,
				     unsigned long parent_rate)
{
	struct dsi_pll_12nm *pll = to_pll_12nm(hw_clk_to_pll(hw));

	pll->vco_current_rate = rate;
	return 0;
}

static unsigned long dsi_pll_12nm_vco_recalc_rate(struct clk_hw *hw,
						  unsigned long parent_rate)
{
	struct dsi_pll_12nm *pll = to_pll_12nm(hw_clk_to_pll(hw));
	u32 m_div;

	/*
	 * Downstream lê m_div do HW (util.c:792-829) e retorna 0 com GDSC
	 * desligado. Proposta: só ler HW se pll_on; senão, taxa guardada.
	 */
	if (!pll->base.pll_on)
		return pll->vco_current_rate;

	m_div = (pll_read(pll->mmio + DSIPHY_PLL_LOOP_DIV_RATIO_0) & 0x3f) |
		((pll_read(pll->mmio + DSIPHY_PLL_LOOP_DIV_RATIO_1) & 0x3f) << 6);
	return div_u64((u64)VCO_REF_CLK_RATE * m_div, 4);
}

static int dsi_pll_12nm_vco_prepare(struct clk_hw *hw)
{
	struct msm_dsi_pll *base_pll = hw_clk_to_pll(hw);
	struct dsi_pll_12nm *pll = to_pll_12nm(base_pll);
	int ret;

	if (pll->vco_cached_rate &&
	    pll->vco_cached_rate == pll->vco_current_rate) {
		/* mesmo rate do unprepare anterior: downstream re-seta */
	}
	if (pll_read(pll->mmio + DSIPHY_SYS_CTRL) & BIT(7))
		return pll_12nm_relock(pll);

	pll_12nm_calc_reg(pll);
	if (pll->ssc_en)
		pll_12nm_calc_ssc(pll);
	pll_12nm_commit(pll);

	ret = pll_12nm_enable_seq(base_pll);
	if (!ret)
		base_pll->pll_on = true;
	return ret;
}

static void dsi_pll_12nm_vco_unprepare(struct clk_hw *hw)
{
	struct msm_dsi_pll *base_pll = hw_clk_to_pll(hw);
	struct dsi_pll_12nm *pll = to_pll_12nm(base_pll);

	pll->vco_cached_rate = pll->vco_current_rate;
	pll_12nm_disable_seq(base_pll);
	base_pll->pll_on = false;
}

static int dsi_pll_12nm_vco_enable(struct clk_hw *hw)
{
	struct msm_dsi_pll *base_pll = hw_clk_to_pll(hw);
	struct dsi_pll_12nm *pll = to_pll_12nm(base_pll);
	u32 data;

	if (!base_pll->pll_on)
		return -EINVAL;
	data = pll_read(pll->mmio + DSIPHY_SSC0);
	data |= BIT(6);		/* GP_CLK_EN */
	pll_write(pll->mmio + DSIPHY_SSC0, data);
	wmb();
	return 0;
}

static void dsi_pll_12nm_vco_disable(struct clk_hw *hw)
{
	struct dsi_pll_12nm *pll = to_pll_12nm(hw_clk_to_pll(hw));
	u32 data;

	/* proposta: disable só tira GP_CLK_EN; unprepare desliga tudo */
	data = pll_read(pll->mmio + DSIPHY_SSC0);
	data &= ~BIT(6);
	pll_write(pll->mmio + DSIPHY_SSC0, data);
	wmb();
}

static const struct clk_ops clk_ops_dsi_pll_12nm_vco = {
	.round_rate = msm_dsi_pll_helper_clk_round_rate,
	.set_rate = dsi_pll_12nm_vco_set_rate,
	.recalc_rate = dsi_pll_12nm_vco_recalc_rate,
	.prepare = dsi_pll_12nm_vco_prepare,
	.unprepare = dsi_pll_12nm_vco_unprepare,
	.enable = dsi_pll_12nm_vco_enable,
	.disable = dsi_pll_12nm_vco_disable,
};

/*
 * Byte provider: post_div é função única da faixa do byte
 * (faixas VCO/(4*post) não se sobrepõem). Nosso alvo: byte 83-89 MHz
 * -> post 4, VCO pedido 1.34-1.42 GHz.
 */
static int byte_determine_rate(struct clk_hw *hw,
			       struct clk_rate_request *req)
{
	int sel;

	for (sel = 0; sel < 6; sel++) {
		unsigned long vco = req->rate * 4 * BIT(sel);

		if (vco >= VCO_MIN_RATE && vco <= VCO_MAX_RATE) {
			req->best_parent_rate = vco;
			req->rate = vco / (4 * BIT(sel));
			return 0;
		}
	}
	return -EINVAL;
}

static int byte_set_rate(struct clk_hw *hw, unsigned long rate,
			 unsigned long parent_rate)
{
	struct dsi_pll_12nm *pll = byte_hw_to_pll_12nm(hw);
	int sel;

	for (sel = 0; sel < 6; sel++)
		if (parent_rate == rate * 4 * BIT(sel) ||
		    (rate * 4 * BIT(sel) >= VCO_MIN_RATE &&
		     rate * 4 * BIT(sel) <= VCO_MAX_RATE))
			break;
	if (sel == 6)
		return -EINVAL;
	pll->param.post_div_mux = sel;	/* só guarda; commit no prepare */
	return 0;
}

static unsigned long byte_recalc_rate(struct clk_hw *hw,
				      unsigned long parent_rate)
{
	struct dsi_pll_12nm *pll = byte_hw_to_pll_12nm(hw);

	return parent_rate / (4 * BIT(pll->param.post_div_mux));
}

static const struct clk_ops clk_ops_dsi_pll_12nm_byte = {
	.determine_rate = byte_determine_rate,
	.set_rate = byte_set_rate,
	.recalc_rate = byte_recalc_rate,
};

/*
 * Pixel provider: divisor total D = gp_div * pixel_div.
 * Host pede byte antes de pixel (dsi_host.c v2:589-622, 6g:512-544),
 * então o VCO já tem taxa: D = round(vco/pixel), sem mexer no VCO.
 * Fatoração proposta: menor gp possível (D=16 -> gp=1, pixel_div=16).
 * Downstream não documenta a escolha; validar lendo PLL_CTRL[7:5]/SSC9
 * no 4.9 (RELATORIO.md seção 7).
 */
static int factor_pixel_div(u32 d, u32 *gp_sel, u32 *pixel_div)
{
	int sel;

	for (sel = 0; sel < 6; sel++) {
		u32 gp = BIT(sel);

		if (d % gp == 0 && d / gp >= 1 && d / gp <= 128) {
			*gp_sel = sel;
			*pixel_div = d / gp;
			return 0;
		}
	}
	return -EINVAL;
}

static int pixel_determine_rate(struct clk_hw *hw,
				struct clk_rate_request *req)
{
	struct dsi_pll_12nm *pll = pixel_hw_to_pll_12nm(hw);
	unsigned long vco = clk_hw_get_rate(req->best_parent_hw);
	u32 d, gp_sel, pixel_div;

	if (!vco) {
		/* fora da ordem do host: assume D=16 (byte=pixel, 3 lanes) */
		req->best_parent_rate = req->rate * 16;
		return 0;
	}
	d = DIV_ROUND_CLOSEST(vco, req->rate);
	/* D não-fatorável (ex.: primo >128): tenta vizinhos */
	while (factor_pixel_div(d, &gp_sel, &pixel_div) && d > 1)
		d--;
	req->best_parent_rate = vco;	/* não muda o VCO do byte */
	req->rate = vco / d;
	(void)pll;
	return 0;
}

static int pixel_set_rate(struct clk_hw *hw, unsigned long rate,
			  unsigned long parent_rate)
{
	struct dsi_pll_12nm *pll = pixel_hw_to_pll_12nm(hw);
	u32 d, gp_sel, pixel_div;

	if (!rate || !parent_rate)
		return -EINVAL;
	d = DIV_ROUND_CLOSEST(parent_rate, rate);
	while (factor_pixel_div(d, &gp_sel, &pixel_div) && d > 1)
		d--;
	if (factor_pixel_div(d, &gp_sel, &pixel_div))
		return -EINVAL;
	pll->param.gp_div_mux = gp_sel;		/* só guarda */
	pll->param.pixel_divhf = pixel_div - 1;	/* só guarda */
	return 0;
}

static unsigned long pixel_recalc_rate(struct clk_hw *hw,
				       unsigned long parent_rate)
{
	struct dsi_pll_12nm *pll = pixel_hw_to_pll_12nm(hw);
	u32 d = BIT(pll->param.gp_div_mux) * (pll->param.pixel_divhf + 1);

	return d ? parent_rate / d : 0;
}

static const struct clk_ops clk_ops_dsi_pll_12nm_pixel = {
	.determine_rate = pixel_determine_rate,
	.set_rate = pixel_set_rate,
	.recalc_rate = pixel_recalc_rate,
};

/* ---- provider / save-restore / init (molde dsi_pll_10nm.c) ---- */

static int dsi_pll_12nm_get_provider(struct msm_dsi_pll *base_pll,
				     struct clk **byte_clk_provider,
				     struct clk **pixel_clk_provider)
{
	struct dsi_pll_12nm *pll = to_pll_12nm(base_pll);

	if (byte_clk_provider)
		*byte_clk_provider = pll->hw_data->hws[DSI_BYTE_PLL_CLK]->clk;
	if (pixel_clk_provider)
		*pixel_clk_provider = pll->hw_data->hws[DSI_PIXEL_PLL_CLK]->clk;
	return 0;
}

static void dsi_pll_12nm_save_state(struct msm_dsi_pll *base_pll)
{
	/* param + vco_current_rate já vivem no priv; nada a ler do HW */
}

static int dsi_pll_12nm_restore_state(struct msm_dsi_pll *base_pll)
{
	struct dsi_pll_12nm *pll = to_pll_12nm(base_pll);
	int ret;

	/* reset da PHY apaga regs do PLL (dsi_phy.c:806-818) */
	if (!base_pll->pll_on || !pll->vco_current_rate)
		return 0;
	pll_12nm_calc_reg(pll);
	if (pll->ssc_en)
		pll_12nm_calc_ssc(pll);
	pll_12nm_commit(pll);
	ret = pll_12nm_enable_seq(base_pll);
	if (!ret)
		ret = dsi_pll_12nm_vco_enable(&base_pll->clk_hw);
	return ret;
}

static void dsi_pll_12nm_destroy(struct msm_dsi_pll *base_pll)
{
	struct dsi_pll_12nm *pll = to_pll_12nm(base_pll);

	of_clk_del_provider(pll->pdev->dev.of_node);
	clk_hw_unregister(&pll->pixel_hw);
	clk_hw_unregister(&pll->byte_hw);
	clk_hw_unregister(&base_pll->clk_hw);
}

static int pll_12nm_register(struct dsi_pll_12nm *pll)
{
	struct device *dev = &pll->pdev->dev;
	char vco_name[32], byte_name[32], pixel_name[32];
	struct clk_hw_onecell_data *hw_data;
	int ret;

	hw_data = devm_kzalloc(dev, sizeof(*hw_data) +
			       NUM_PROVIDED_CLKS * sizeof(struct clk_hw *),
			       GFP_KERNEL);
	if (!hw_data)
		return -ENOMEM;

	snprintf(vco_name, sizeof(vco_name), "dsi%dvco_clk", pll->id);
	snprintf(byte_name, sizeof(byte_name), "dsi%dpllbyte", pll->id);
	snprintf(pixel_name, sizeof(pixel_name), "dsi%dpll", pll->id);

	pll->base.clk_hw.init = &(struct clk_init_data) {
		.name = vco_name,
		.ops = &clk_ops_dsi_pll_12nm_vco,
		.parent_names = (const char *[]){ "xo" },
		.num_parents = 1,
		.flags = CLK_IGNORE_UNUSED,
	};
	ret = clk_hw_register(dev, &pll->base.clk_hw);
	if (ret)
		return ret;

	pll->byte_hw.init = &(struct clk_init_data) {
		.name = byte_name,
		.ops = &clk_ops_dsi_pll_12nm_byte,
		.parent_hws = (const struct clk_hw *[]){ &pll->base.clk_hw },
		.num_parents = 1,
		.flags = CLK_SET_RATE_PARENT,
	};
	ret = clk_hw_register(dev, &pll->byte_hw);
	if (ret)
		goto err_vco;
	hw_data->hws[DSI_BYTE_PLL_CLK] = &pll->byte_hw;

	pll->pixel_hw.init = &(struct clk_init_data) {
		.name = pixel_name,
		.ops = &clk_ops_dsi_pll_12nm_pixel,
		.parent_hws = (const struct clk_hw *[]){ &pll->base.clk_hw },
		.num_parents = 1,
		.flags = CLK_SET_RATE_PARENT,
	};
	ret = clk_hw_register(dev, &pll->pixel_hw);
	if (ret)
		goto err_byte;
	hw_data->hws[DSI_PIXEL_PLL_CLK] = &pll->pixel_hw;

	hw_data->num = NUM_PROVIDED_CLKS;
	pll->hw_data = hw_data;
	ret = of_clk_add_hw_provider(dev->of_node, of_clk_hw_onecell_get,
				     hw_data);
	if (ret)
		goto err_pixel;
	return 0;

err_pixel:
	clk_hw_unregister(&pll->pixel_hw);
err_byte:
	clk_hw_unregister(&pll->byte_hw);
err_vco:
	clk_hw_unregister(&pll->base.clk_hw);
	return ret;
}

struct msm_dsi_pll *msm_dsi_pll_12nm_init(struct platform_device *pdev,
					  int id)
{
	struct dsi_pll_12nm *pll;
	struct msm_dsi_pll *base_pll;
	struct device *dev = &pdev->dev;
	int ret;

	pll = devm_kzalloc(dev, sizeof(*pll), GFP_KERNEL);
	if (!pll)
		return ERR_PTR(-ENOMEM);
	pll->pdev = pdev;
	pll->id = id;

	/* reg "dsi_pll" = 0x400 (PLL_CTRL=0x3f8; stock pll_base 0x400) */
	pll->mmio = msm_ioremap(pdev, "dsi_pll", "DSI_PLL");
	if (IS_ERR_OR_NULL(pll->mmio))
		return ERR_PTR(-ENOMEM);

	/*
	 * SSC do DT, mesmos nomes downstream (mdss-pll.c:268-285) e clamp
	 * (pll12.c:688-701). SDM439: en, 31500 Hz, 5000 ppm
	 * (sdm439.dtsi:422-425). Desligar no DTS se o painel for
	 * hlt_jd9365d/gx_st7703/gx_hsd_st7703 (mdss-pll.c:271-276).
	 */
	pll->ssc_en = of_property_read_bool(dev->of_node,
					    "qcom,dsi-pll-ssc-en");
	if (pll->ssc_en) {
		of_property_read_u32(dev->of_node, "qcom,ssc-frequency-hz",
				     &pll->ssc_freq);
		of_property_read_u32(dev->of_node, "qcom,ssc-ppm",
				     &pll->ssc_ppm);
		if (!pll->ssc_freq || pll->ssc_freq < 30000 ||
		    pll->ssc_freq > 33000)
			pll->ssc_freq = 30000;
		if (!pll->ssc_ppm || pll->ssc_ppm > 5000)
			pll->ssc_ppm = 5000;
	}

	base_pll = &pll->base;
	base_pll->min_rate = VCO_MIN_RATE;
	base_pll->max_rate = VCO_MAX_RATE;
	base_pll->en_seq_cnt = 1;
	base_pll->enable_seqs[0] = pll_12nm_enable_seq;
	base_pll->disable_seq = pll_12nm_disable_seq;
	base_pll->get_provider = dsi_pll_12nm_get_provider;
	base_pll->destroy = dsi_pll_12nm_destroy;
	base_pll->save_state = dsi_pll_12nm_save_state;
	base_pll->restore_state = dsi_pll_12nm_restore_state;

	ret = pll_12nm_register(pll);
	if (ret)
		return ERR_PTR(ret);
	return base_pll;
}
