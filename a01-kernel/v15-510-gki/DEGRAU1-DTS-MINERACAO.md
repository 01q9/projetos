# Degrau 1 — mineração do DTB stock do A01 (a01q/SDM439)

Pesquisa somente leitura, 2026-12-15. Nada compilado de kernel, nada
flashado, aparelho intocado. Fonte: DTB embutido no
`~/workspace/a01-kernel-v14-oc/boot-a01q-v14-oc.img` (header v2,
método do `REPACK-510.md`).

## Arquivos produzidos (nesta pasta)

| Arquivo | Tamanho | sha256 |
|---|---|---|
| `dtb-stock-a01q.dtb` | 608.913 B | `c344b543abd310fdf72d5067d5e2cf68c5d02bce60152e0c0311256744ad4a75` |
| `dtb-stock-a01q-0.dtb` | 302.190 B | `f54e0e1e0d7749054356fba14a4781d3d15b0bb1e935542358cb1256c587f8fd` |
| `dtb-stock-a01q-1.dtb` | 306.723 B | `15d91e9d4a661edacadbd530f475b5c51bfe1e2d73c12e11bdfd490a45ac0287` |
| `dtb-stock-a01q-0.dts` | decompilado do FDT[0] | `7700287dfed73a5cbc2fbe73e4f698acd2d7968a47ec453a617eb17a399a6a96` |
| `dtb-stock-a01q-1.dts` | decompilado do FDT[1] | `ccd0bd543ed2db22dc6ea43900bca763aa6dcc8baf0b846ccb8d86ac76698cf7` |
| `dtb-stock-a01q.dts` | cópia do `-1.dts` (o SDM439) | idem acima |

Extração: header v2, `page_size=2048`, `name=msm8937`,
kernel 13.448.416 B @2048, ramdisk 1.709.399 B @13.451.264
(sha256 confere com o REPACK), second/recovery_dtbo = 0,
**DTB 608.913 B @15.161.344**, `dtb_addr=0x181f00000`.
Cmdline herdada idêntica à documentada no `REPACK-510.md`.

## Achado principal 1: o "DTB" são DOIS FDTs concatenados

O blob de 608.913 B não é um FDT só: são dois FDTs colados, sem
padding, e o ABL escolhe pelo `qcom,msm-id`:

| | FDT[0] @0 | FDT[1] @302.190 |
|---|---|---|
| model | `Qualcomm Technologies, Inc. MSM8953 + PMI632 SOC` | `Qualcomm Technologies, Inc. SDM439 MTP` |
| compatible | `qcom,msm8953` | `qcom,sdm439` |
| `qcom,msm-id` | `<0x126 0x00>` (294) | `<0x161 0x00>` (353) |
| `qcom,pmic-id` | `<0x10016 0x25 0x00 0x00>` | idem |
| `qcom.pmic-name` | `PMI632` | `PMI632` |
| totalsize | 302.190 B | 306.723 B |

**O A01 (SDM439) usa o FDT[1].** O FDT[0] MSM8953 é carona do build
Samsung/Qualcomm (mesma família, PMIC igual). Diferenças relevantes:
reserved-memory do modem/adsp/wcnss muda de endereço/tamanho (abaixo),
FDT[1] tem `gpu_region` e `input_booster` e `qcom,kgsl-hyp` a mais,
FDT[0] tem um `regulator@01946004` a mais. Todo o resto da mineração
abaixo é do FDT[1].

**Não há `qcom,board-id` em nenhum dos dois.** Ou seja: a
diferenciação de placa (o que faz isto ser um A01 e não a placa de
referência) **não está no boot.img** — está no **DTBO**.

## Achado principal 2: é DTB de referência (MTP), não da placa A01

Evidências de que o FDT[1] é o DTS genérico SDM439 MTP da Qualcomm,
e que painel/touch/bateria reais do A01 vivem no overlay DTBO
(partição separada, fora do boot.img):

- **Nenhum nó de painel**: sem `qcom,mdss-dsi-panel`, sem timing,
  sem resolução. Só o controlador DSI (abaixo). A resolução
  720×1520 conhecida vem do relato cheip-os citado no plano, não
  daqui.
- **Nenhum touch**: nenhum nó touch/synaptics/focal/novatek/etc.
  Só os grupos de pinctrl `pmx_ts_int_*`/`pmx_ts_reset_*` (GPIO
  65/64) esperando o nó que o DTBO injeta.
- **SDHCI `status = "disabled"`** nos dois controladores — quem
  habilita eMMC/SD é o DTBO.
- **I2C**: só `i2c@78b6000` (i2c2) está `okay`, com dois codecs de
  áudio `qcom,wsa881x-i2c-codec` @0x0f e @0x45. i2c3/i2c4/i2c5
  `disabled` e vazios — touch/sensores entram via DTBO.
- **Perfis de bateria são de referência Qualcomm**:
  `qcom,ascent_3450mah` (4,35 V máx, fastchg 3450 mA) e
  `qcom,mlp356477_2800mah` (4,40 V, 4200 mA) — nenhum dos dois é
  necessariamente a bateria do A01; o perfil real deve vir no DTBO.
- Único resquício Samsung no FDT inteiro: `usb-notifier`
  (`samsung,usb-notifier`) e o `input_booster`.

**Consequência pro degrau 1:** o DTB stock minera a *cola do SoC*
(endereços, IRQs, reserved-memory, PMIC, clocks de referência), mas
**painel, touch, bateria real, GPIOs de placa e enables finais só
saem do DTBO**. Próximo passo de mineração (quando autorizado, sem
flash): extrair a partição `dtbo` do aparelho (leitura via
TWRP/adb/`dd` em `/dev/block/by-name/dtbo`) ou de um firmware stock
SM-A015M, separar os overlays (dtbo.img tem header próprio +
múltiplas entradas com board-id) e decompilar. Sem isso, o DTS novo
nasce sem tela e sem touch — exatamente o gargalo que o plano já
previa.

## dtc/fdtdump na VM

Não existem no PATH (`dtc: command not found`; apt sem listas, como
no degrau 0). Obtido compilando **só a ferramenta host** a partir das
fontes já presentes em `common-android13-5.10/scripts/dtc`
(DTC 1.6.0), com o flex 2.6.4/bison 3.8.2 de `toolchain-host/bin/` e
o gcc do sistema; saída em `/tmp/dtc-build/dtc` (efêmero — some no
reboot da VM; receita: gerar `dtc-parser.tab.c`/`dtc-lexer.lex.c`
com bison/flex, compilar os `.c` de `scripts/dtc` + `libfdt/*.c`
com `-I scripts/dtc -I scripts/dtc/libfdt`, com um stub de
`dt_to_yaml` porque não há libyaml na VM). `fdtdump` não compilou
(include de tipos do libfdt) e não fez falta.

Validação: `dtb-stock-a01q.dts` recompilado com esse dtc gera DTB
**byte-idêntico** ao FDT[1] extraído (306.723 B, `cmp` limpo).
Warnings de decompilação são só `unit_address_vs_reg` (cosméticos,
típicos de DT downstream).

## Dados minerados (FDT[1] SDM439)

### Raiz / memória / chosen

- `#address-cells/#size-cells = <2>/<2>`, `interrupt-parent` = GIC.
- `/memory`: `device_type="memory"`, **`reg = <0 0 0 0>`** — o ABL
  preenche em boot. Um DTS mainline precisa do reg real: base
  0x80000000 (kernel carrega em 0x80008000; `alloc-ranges` das
  regiões dinâmicas começam em 0x80000000) e tamanho a confirmar
  (2 GiB no aparelho da Lizi → `<0x0 0x80000000 0x0 0x80000000>`;
  confirmar via `/proc/device-tree/memory` ou dmesg no 4.9).
- `/chosen`: `bootargs = "sched_enable_hmp=1 kpti=0"` (o resto da
  cmdline vem do header do boot.img).
- `/psci`: `arm,psci-1.0`, `method="smc"`.
- `/firmware/android/vbmeta` presente (AVB).
- `__symbols__` com 728 símbolos (DTB compilado com `-@`, pronto pra
  overlay — confirma o desenho base+DTBO).

### reserved-memory (sobrevive literal pro DTS novo)

Fixas (`removed-dma-pool`, `no-map`):

| Região | Endereço | Tamanho |
|---|---|---|
| `other_ext_region` | 0x85b00000 | 0x0d00000 (13 MiB) |
| `modem_region` | 0x86800000 | 0x5a00000 (90 MiB) |
| `adsp_fw_region` | 0x8c200000 | 0x1400000 (20 MiB) |
| `wcnss_fw_region` | 0x8d600000 | 0x700000 (7 MiB) |
| `splash_region` | 0x90000000 (nome diz @83000000, reg manda) | 0x1400000 (20 MiB) |

Dinâmicas (`shared-dma-pool`, `reusable`, alinhamento 4 MiB salvo
nota): `venus_region` 8 MiB (alloc-ranges 0x80000000+256 MiB),
`secure_region` 112 MiB, `qseecom_region` 16 MiB,
`qseecom_ta_region` 16 MiB (alloc-ranges 0+4 GiB), `adsp_region`
4 MiB, `mem_dump_region` 4 MiB (sem alinhamento declarado),
`gpu_region` 8 MiB (alloc-ranges 0x80000000+256 MiB).

Notas: `smem` fica em 0x86300000+1 MiB (entre other_ext e modem —
coerente com o mapa). No FDT[0] MSM8953 modem é 80 MiB e
adsp_fw/wcnss deslocam; **usar os valores do FDT[1]**.
Sem entradas no memreserve map do header FDT (primeira entrada
0,0) — tudo via `/reserved-memory`.

### CPUs

8× `arm,cortex-a53`, `enable-method="psci"`. cluster0 = cpu@0..3
(reg 0–3, efficiency 0x400), cluster1 = cpu@100..103 (reg
0x100–0x103, efficiency 0x466). Tabelas downstream
(`qcom,msm-cpufreq`, kHz): table-0 = 960000, 1305600, 1497600,
1708800, 1804800, **1958400**; table-4 = 768000, 998400, 1171200,
**1305600**. (Tetos de OPP acima dos caps stock 1,708/1,171 GHz
conhecidos do v13/v14 — speed-bin/fuse limita em runtime; não
inventar tensão a partir daqui.)

### Cola do SoC (endereços/IRQs que o DTS novo herda)

| Bloco | Compatible downstream | reg | IRQ (SPI) |
|---|---|---|---|
| GIC | `qcom,msm-qgic2` | 0xb000000+0x1000, 0xb002000+0x1000 | — |
| TLMM pinctrl | `qcom,msm8937-pinctrl` | 0x1000000+0x300000 | SPI 208 |
| GCC | `qcom,gcc-sdm439` | 0x1800000+0x80000 (+apcs_c1 0xb016000, apcs_c0 0xb116000, efuse 0xa6018) | — |
| Watchdog | `qcom,msm-watchdog` | 0xb017000+0x1000 | SPI 3/4, bark 13000 ms, pet 9360 ms |
| Restart/pshold | `qcom,pshold` | 0x4ab000+4 (+tcsr 0x193d100) | — |
| TSENS | `qcom,msm8937-tsens` | 0x4a8000/0x4a9000/0xa4000 (+0x1000 cada) | SPI 184 |
| SPMI arbiter | `qcom,spmi-pmic-arb` | 0x200f000+0x1000 (+chnls/obsrvr/intr/cnfg) | SPI 190 |
| SDHCI1 (eMMC) | `qcom,sdhci-msm` | 0x7824900+0x500, core 0x7824000+0x800, cmdq 0x7824e00+0x200 | SPI 123/138, bus-width 8, `disabled` na base |
| SDHCI2 (SD) | `qcom,sdhci-msm` | 0x7864900+0x500, core 0x7864000+0x800 | SPI 125/221, bus-width 4, `disabled` na base |
| USB HS OTG | `qcom,hsusb-otg` | core 0x78db000+0x400, phy_csr 0x6c000+0x200 | SPI 134/140 |
| MDP5 | `qcom,mdss_mdp` | 0x1a00000+0x90000, vbif 0x1ab0000+0x1040 | SPI 72, max-mixer/pipe-width 2048, max-clk 320 MHz |
| DSI ctrl0 | `qcom,mdss-dsi-ctrl` | ctrl 0x1a94000+0x300, phy 0x1a94400+0x400, mmss_misc 0x193e000+0x30 | vdd=L17, vddio=L6 |
| DSI ctrl1 | idem | 0x1a96000/0x1a96400 | `disabled` (painel single-DSI) |
| DSI PLL | `qcom,mdss_dsi_pll_sdm439` | 0x1a94400/0x1a96400 (+0x400) | — |
| GPU KGSL | `qcom,kgsl-3d0` | 0x1c00000+0x40000, qfprom 0xa0000+0x6fff | SPI 33, chipid 0x05000500 (Adreno 505) |
| SMEM | `qcom,smem` | 0x86300000+0x100000 (+irq 0xb011008, aux 0x60000, targ 0x193d000) | — |
| IMEM | `qcom,msm-imem` | 0x8600000+0x1000 | — |
| Timer | `arm,armv8-timer` | — | PPI 2/3/4/1, clock 19,2 MHz |
| UART console | `qcom,msm-uartdm-v1.4` | serial@78b0000+0x200 | `disabled`, pinos gpio4/5 (blsp_uart2) |
| I2C | `qcom,i2c-msm-v2` | 0x78b6000 (okay), 0x78b7000, 0x78b8000, 0x7af5000 (disabled), +0x600 cada | pinos abaixo |
| WCNSS WLAN | `qcom,wcnss_wlan` | 0xa000000+0x280000 | pronto@0xa21b000, fw `wcnss` |
| Modem MSS | `qcom,pil-q6v55-mss` | 0x4080000+0x100 | fw `modem` |
| LPASS | `qcom,pil-tz-generic` | 0xc200000+0x100 | fw `adsp` |
| Venus | `qcom,msm-vidc`/`pil-tz-generic` | 0x1d00000+0x4000 / 0x1de0000 | fw `venus` |

GPU pwrlevels (speed-bin 0): 650/560/510/400/320 MHz + 19,2 MHz
idle — teto 650 MHz confere com o já investigado no v15-gpu-oc.
Bins 4/5/10 têm tetos menores (560/510/320).

Reguladores RPM (`qcom,rpm-smd`, canal `rpm_requests` tipo 0xf):
S1–S4, S7 (+level/ao/so), L1–L17, L19, L22, L23, clk0. Supplies
já mapeados que importam: GCC vdd_dig=S2-level, vdd_sr2/hf_pll=
L7-ao; DSI vdd=L17, vddio=L6; USB hsusb_vdd_dig=L23, 1p8=L7,
3p3=L13, vbus_otg=smb5-vbus (PMI632). GDSCs em 0x184c018,
0x184c028, 0x184d078 (MDP vdd), 0x185701c, 0x1858034, 0x185806c,
0x1858078, 0x185901c (GPU vdd), 0x185904c (GPU vddcx) etc.

Zonas térmicas: 42 zonas downstream (xo-therm, apc1-cpu*-usr/step/
lowf, gpu-usr/step/lowf, pm8953_tz, pmi632_tz, quiet-therm, pa-therm0,
pmi-ibat/vbat…) — referência, não portar literal.

### PM8953 / PMI632 (SPMI, 4 slaves)

- **PM8953 @0**: revid@0x100, power-on@0x800 (pon_1 kpdpwr
  linux,code 0x74=116, pon_2 resin 0x72=114), temp-alarm@0x2400,
  coincell@0x2800, mpps@0xa000 (pa_therm1), gpios@0xc000
  (tasha_mclk), vadc@0x3100, adc-tm@0x3400, rtc@0x6000/0x6100,
  typec@0xbf00 `disabled`.
- **PM8953 @1**: pwms@0xbc00 `disabled`, spm-regulator@0x2000,
  analog-codec@0xf000 `okay` (msm-dig-codec).
- **PMI632 @2**: revid, power-on@0x800 (secondary-pon,
  s3-src="kpdpwr-and-resin"), vadc-hc@0x3100, adc-tm-hc@0x3500,
  temp-alarm@0x2400, pinctrl/gpio@0xc000 (quiet_therm, smb_therm),
  **qpnp-smb5** (chgr@0x1000, dcdc@0x1100, batif@0x1200,
  usb@0x1300, typec@0x1500, misc@0x1600, schgm-flash@0xa600,
  smb5-vbus), **qpnp-qg** (qgauge@0x4800, qg-sdam@0xb100),
  bcl@0x3d00, pbs@0x7400, sdam@0xb600.
- **PMI632 @3**: vibrator-ldo@0x5700 (3,0 V), pwms/lpg@0xb300
  (lpg 1–3), tri-led@0xd000, **qpnp-lcdb@0xec00** (bias do display:
  ldo/ncp 4,0–6,0 V, bst 4,7–6,275 V), flash-led-v2@0xd300 `okay`.

Charging (valores de referência MTP, DTBO pode sobrescrever):
smb5 `thermal-mitigation` = 3,0/2,5/2,0/1,5/1,0/0,5 A,
auto-recharge-soc 98, flash-disable-soc 10, sw-jeita + step-charging
ligados; qg iterm 100 mA, hold-soc-while-full, linearize-soc.
Sem nó `wled`/backlight na base — backlight do painel também é
DTBO (provavelmente via PMI632 WLED ou PWM/LPG).

### GPIOs críticos (grupos de pinctrl da base)

| Função | GPIO | Config |
|---|---|---|
| Touch INT | 65 | pull-up, drive 8 |
| Touch RESET | 64 | pull-up, drive 8 |
| Teclas (gpio_key) | 91, 127, 128 | pull-up, drive 2 |
| SD card detect | 67 | pull-up, drive 2 |
| MDP TE/vsync | 24 | função mdp_vsync, pull-down |
| DSI (reset/enables) | 60, 98, 99 | output-high ativo / pull-down suspend |
| I2C2 (áudio WSA) | 6, 7 | blsp_i2c2 |
| I2C3 | 10, 11 | blsp_i2c3 |
| I2C4 | 14, 15 | blsp_i2c4 |
| I2C5 | 18, 19 | blsp_i2c5 |
| UART console | 4, 5 | blsp_uart2 |
| WCNSS 5-wire | 76–80 | wcss_wlan* |
| Flash LED traseiro/frontal | 33 / 50 | output, drive 16 |
| USB-C int (referência) | 97, 131 | pull-up |

Atenção: são os grupos da placa de referência; o DTBO do A01 pode
remanejar (principalmente teclas, touch e DSI enables). Tratar como
hipótese forte, não verdade de placa.

### Display/touch — o que NÃO deu pra minerar

Resolução, timings DSI (porch, lanes, clock), comandos de init do
painel, modelo/endereço I2C do touch, supplies do painel, backlight:
**ausentes da base**. Só há o controlador (DSI ctrl0 single-link,
ctrl1 disabled, PLL SDM439, MDP5 max 2048 de largura, TE no GPIO24,
LCDB no PMI632 pra bias ±). Tudo de painel/touch depende do DTBO.

## Esqueleto proposto de DTS do A01 (mainline-style)

Esqueleto de trabalho pro degrau 1 — **não compila como está**:
compatibles de cola (gcc/pinctrl/rpmpd do SDM439) dependem do
backport da msm89x7-mainline citado no plano, e os blocos marcados
`DTBO:` só fecham com a mineração do dtbo. Endereços/IRQs/
reserved-memory são os minerados acima.

```dts
// SPDX-License-Identifier: GPL-2.0
/dts-v1/;
#include <dt-bindings/gpio/gpio.h>
#include <dt-bindings/interrupt-controller/arm-gic.h>
#include <dt-bindings/interrupt-controller/irq.h>
#include <dt-bindings/input/input.h>

/ {
	model = "Samsung Galaxy A01";
	compatible = "samsung,a01q", "qcom,sdm439";
	/* ABL/DTBO: manter qcom,msm-id = <353 0> se o boot continuar
	 * passando por overlay; sem DTBO, msm-id/board-id viram
	 * só documentação. */
	qcom,msm-id = <0x161 0x00>;

	aliases {
		serial0 = &blsp2_uart2;   /* 0x78b0000, gpio4/5 */
		mmc0 = &sdhc1;            /* eMMC 0x7824900 */
		mmc1 = &sdhc2;            /* SD 0x7864900 */
	};

	chosen {
		/* cmdline real continua vindo do header v2 do boot.img */
		stdout-path = "serial0:115200n8";
	};

	memory@80000000 {
		device_type = "memory";
		/* TODO confirmar tamanho (ABL preenche no stock);
		 * 2 GiB no aparelho conhecido */
		reg = <0x0 0x80000000 0x0 0x80000000>;
	};

	reserved-memory {
		#address-cells = <2>;
		#size-cells = <2>;
		ranges;

		other_ext_region: other-ext@85b00000 {
			compatible = "removed-dma-pool";
			no-map;
			reg = <0x0 0x85b00000 0x0 0xd00000>;
		};
		modem_region: modem@86800000 {
			compatible = "removed-dma-pool";
			no-map;
			reg = <0x0 0x86800000 0x0 0x5a00000>;
		};
		adsp_fw_region: adsp-fw@8c200000 {
			compatible = "removed-dma-pool";
			no-map;
			reg = <0x0 0x8c200000 0x0 0x1400000>;
		};
		wcnss_fw_region: wcnss-fw@8d600000 {
			compatible = "removed-dma-pool";
			no-map;
			reg = <0x0 0x8d600000 0x0 0x700000>;
		};
		splash_region: splash@90000000 {
			reg = <0x0 0x90000000 0x0 0x1400000>;
		};
		/* dinâmicas: venus 8M, secure 112M, qseecom 16M,
		 * qseecom-ta 16M, adsp 4M, mem-dump 4M, gpu 8M —
		 * shared-dma-pool/reusable, align 4M (ver tabela) */
	};

	psci {
		compatible = "arm,psci-1.0";
		method = "smc";
	};

	cpus {
		#address-cells = <1>;
		#size-cells = <0>;
		/* cpu@0..3 (cluster0) + cpu@100..103 (cluster1),
		 * arm,cortex-a53, enable-method = "psci" */
	};

	soc {
		compatible = "simple-bus";
		#address-cells = <1>;
		#size-cells = <1>;
		ranges;

		gic: interrupt-controller@b000000 {
			compatible = "qcom,msm-qgic2"; /* TODO mainline */
			reg = <0xb000000 0x1000>, <0xb002000 0x1000>;
			interrupt-controller;
			#interrupt-cells = <3>;
		};

		timer {
			compatible = "arm,armv8-timer";
			interrupts = <GIC_PPI 2 IRQ_TYPE_LEVEL_LOW>,
				     <GIC_PPI 3 IRQ_TYPE_LEVEL_LOW>,
				     <GIC_PPI 4 IRQ_TYPE_LEVEL_LOW>,
				     <GIC_PPI 1 IRQ_TYPE_LEVEL_LOW>;
			clock-frequency = <19200000>;
		};

		tlmm: pinctrl@1000000 {
			compatible = "qcom,msm8937-pinctrl"; /* TODO backport */
			reg = <0x1000000 0x300000>;
			interrupts = <GIC_SPI 208 IRQ_TYPE_LEVEL_HIGH>;
			gpio-controller;
			#gpio-cells = <2>;
			interrupt-controller;
			#interrupt-cells = <2>;
			/* grupos: ts_int gpio65, ts_reset gpio64,
			 * gpio_key 91/127/128, sd_cd gpio67,
			 * mdp_te gpio24, dsi 60/98/99, i2c2..5,
			 * uart gpio4/5, wcnss 76-80 (ver tabela) */
		};

		gcc: clock-controller@1800000 {
			compatible = "qcom,gcc-sdm439"; /* TODO backport */
			reg = <0x1800000 0x80000>;
			#clock-cells = <1>;
			#reset-cells = <1>;
		};

		wdt: watchdog@b017000 {
			compatible = "qcom,msm-watchdog";
			reg = <0xb017000 0x1000>;
			interrupts = <GIC_SPI 3 IRQ_TYPE_LEVEL_HIGH>,
				     <GIC_SPI 4 IRQ_TYPE_LEVEL_HIGH>;
			/* bark 13 s no stock — pet cedo ou ABL estaciona */
		};

		spmi: spmi@200f000 {
			compatible = "qcom,spmi-pmic-arb";
			reg = <0x200f000 0x1000>, <0x2400000 0x800000>,
			      <0x2c00000 0x800000>, <0x3800000 0x200000>,
			      <0x200a000 0x2100>;
			interrupts = <GIC_SPI 190 IRQ_TYPE_LEVEL_HIGH>;
			#address-cells = <1>;
			#size-cells = <1>;
			interrupt-controller;
			#interrupt-cells = <4>;

			pm8953: pmic@0 {
				compatible = "qcom,pm8953", "qcom,spmi-pmic";
				reg = <0 0>;
				/* power-on@800 (116/114), rtc, vadc,
				 * gpio@c000, mpp@a000 */
			};
			pm8953_1: pmic@1 {
				compatible = "qcom,pm8953", "qcom,spmi-pmic";
				reg = <1 0>;
				/* analog-codec@f000, spm-regulator@2000 */
			};
			pmi632: pmic@2 {
				compatible = "qcom,pmi632", "qcom,spmi-pmic";
				reg = <2 0>;
				/* smb5 (chgr@1000...), qg (qgauge@4800),
				 * vadc-hc, gpio@c000, bcl, pbs */
			};
			pmi632_3: pmic@3 {
				compatible = "qcom,pmi632", "qcom,spmi-pmic";
				reg = <3 0>;
				/* lcdb@ec00, vibrator@5700, lpg@b300,
				 * flash-led@d300, tri-led@d000 */
			};
		};

		sdhc1: mmc@7824900 {
			compatible = "qcom,sdhci-msm";
			reg = <0x7824900 0x500>, <0x7824000 0x800>;
			interrupts = <GIC_SPI 123 IRQ_TYPE_LEVEL_HIGH>,
				     <GIC_SPI 138 IRQ_TYPE_LEVEL_HIGH>;
			bus-width = <8>;
			non-removable; /* eMMC; DTBO confirma supplies */
			status = "okay"; /* disabled na base stock */
		};

		sdhc2: mmc@7864900 {
			compatible = "qcom,sdhci-msm";
			reg = <0x7864900 0x500>, <0x7864000 0x800>;
			interrupts = <GIC_SPI 125 IRQ_TYPE_LEVEL_HIGH>,
				     <GIC_SPI 221 IRQ_TYPE_LEVEL_HIGH>;
			bus-width = <4>;
			cd-gpios = <&tlmm 67 GPIO_ACTIVE_LOW>; /* DTBO: confirmar */
			status = "okay";
		};

		usb: usb@78db000 {
			/* mainline: ci-hdrc + phy qcom,msm8916-usb-hs-phy
			 * (a confirmar na msm89x7-mainline);
			 * stock: qcom,hsusb-otg, phy_csr 0x6c000 */
			reg = <0x78db000 0x400>;
			interrupts = <GIC_SPI 134 IRQ_TYPE_LEVEL_HIGH>;
		};

		mdss: display-subsystem@1a00000 {
			/* MDP5 0x1a00000 SPI72 + DSI ctrl0 0x1a94000,
			 * phy 0x1a94400, vdd=L17 vddio=L6, TE gpio24.
			 * DTBO: painel (720x1520?), timings, init,
			 * supplies, backlight — sem DTBO, sem tela. */
		};

		gpu: gpu@1c00000 {
			compatible = "qcom,adreno-505.0"; /* a confirmar */
			reg = <0x1c00000 0x40000>;
			interrupts = <GIC_SPI 33 IRQ_TYPE_LEVEL_HIGH>;
			/* pwrlevels bin0: 650/560/510/400/320 MHz */
		};

		/* i2c2 0x78b6000 (WSA881x @0f/@45), i2c3 0x78b7000,
		 * i2c4 0x78b8000, i2c5 0x7af5000 — DTBO: touch/sensores */
		/* wcnss 0xa000000 + pronto fw "wcnss" (wcn36xx),
		 * modem 0x4080000 fw "modem", lpass 0xc200000 fw "adsp",
		 * venus 0x1d00000 fw "venus", smem 0x86300000,
		 * imem 0x8600000, tsens 0x4a8000 SPI184 */
	};

	/* DTBO: gpio-keys (91/127/128?), bateria real + perfil qg,
	 * painel + backlight, touch (modelo/addr/IRQ/reset),
	 * sensores, câmera, enables de sdhci/i2c, supplies de placa */
};
```

## Lacunas e próximo passo

1. **DTBO é a peça que falta** pra painel/touch/bateria/GPIOs de
   placa/board-id. Minerar de leitura da partição `dtbo` ou de
   firmware stock SM-A015M — nenhum dos dois foi tocado nesta tarefa.
2. Tamanho real de RAM e supplies de placa: confirmar no aparelho
   rodando o 4.9 (`/proc/device-tree`, dmesg) ou no DTBO.
3. Compatibles mainline da cola (gcc/pinctrl/gic/rpmpd SDM439):
   conferir contra a árvore msm89x7-mainline no backport — o
   esqueleto acima usa os nomes downstream como placeholder.
4. O FDT[0] MSM8953 pode ser descartado num DTB novo (só o ABL
   precisa dele se o mesmo boot.img for pra outro SoC — não é o
   caso), mas se o caminho for DTB+DTBO stock no primeiro teste de
   isolamento, manter os dois FDTs e o DTBO intocados.
