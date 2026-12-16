# Degrau 1 — pinctrl + regulators (RPM-SMD/RPMPD) + TSENS: MSM8937/SDM439

Pesquisa somente leitura, 2026-12-15. Nada compilado, nada flashado.
Plano de referência: `PLANO-510.md` (degrau 1, cola do SoC).

**Método / limites:** não existia clone em
`~/workspace/a01-kernel-510-gki/research-msm89x7/` nesta VM (conferido),
então **não clonei pesado**: usei web (lore/patchwork/commits upstream
via espelhos) + leitura direta da árvore local já presente
`common-android13-5.10/` (5.10.276) para o lado "o que o 5.10 já tem /
drift de API". Onde o dado é do SDM439 especificamente e não achei
fonte primária, está marcado **NÃO VERIFICADO** — não tratar como fato.

## Veredito curto

Os três subsistemas são dos pedaços **mais baratos** do degrau 1,
porque a infraestrutura já existe no 5.10 ACK e o que falta é
majoritariamente **tabela de dados + compatible**, não driver novo:

| Peça | No mainline hoje | No 5.10 ACK local | Falta pro A01 |
|---|---|---|---|
| TLMM pinctrl | `pinctrl-msm8917.c` (8917/8937) | core `pinctrl-msm.c/.h` sim; arquivo 8917 **não** | trazer o arquivo + Kconfig/Makefile/binding; confirmar se SDM439 = mesma tabela |
| Regulators RPM-SMD | `qcom_smd-regulator.c` c/ PM8937 (2023-11) e PM8953 | **PM8953 já existe**; PM8937 não | provavelmente nada de tabela (A01 é PM8953); falta compatible do SMD-RPM |
| Regulators SPMI (APC) | `qcom_spmi-regulator.c` c/ PM8937 (2023-11) | PM8950 sim; **PM8953 e PM8937 não** | tabela PM8953 (ou validar reuso da PM8950) |
| RPMPD (genpd VDDCX/VDDMX) | 8917/8937/QM215 (2023-10), MSM8953 (5.16) | driver sim; só 8976/8996/8998/qcs404 | desc do SoC certo — **atenção: 8917/PM8937 ≠ A01/PM8953, rails diferentes** |
| TSENS | MSM8937/8917 v1.4 (2024-12) | `tsens.c`+v0_1/v1/v2 sim; 8937 não | `data_8937` pequeno; confirmar sensores/slopes do SDM439 |

O risco real não é API: é **copiar a variante errada**. 8917/8937 de
referência (Redmi 5A etc.) usam **PM8937**; o A01/SDM439 usa
**PM8953 + PMI632** (plano + relato cheip-os: "PM8953 PWM backlight",
"PMI632 bound on SPMI"). Tabela de regulator/RPMPD do PM8937 no A01
votaria nos rails errados via RPM. Para regulators/RPMPD, o parente
certo é o **MSM8953/PM8953**, não o MSM8917/PM8937. Para pinctrl e
TSENS (blocos do SoC, não do PMIC), o parente é o 8917/8937.

---

## 1. Pinctrl (TLMM)

### Mainline / msm89x7-mainline
- Existe `drivers/pinctrl/qcom/pinctrl-msm8917.c`, Kconfig
  `PINCTRL_MSM8917` = "Qualcomm 8917/8937 pin controller driver",
  descrito como TLMM do MSM8917 **e** MSM8937 (um arquivo só pros
  dois). Em 2026-11 ainda mexiam no Kconfig dele (restringir a ARM64,
  `default ARCH_QCOM`, arquivo `drivers/pinctrl/qcom/Kconfig.msm` —
  ou seja, no mainline atual o Kconfig já foi fatiado; no 5.10 é um
  `Kconfig` único).
- DTS companheiro: `arch/arm64/boot/dts/qcom/msm8917.dtsi` +
  `msm8917-pins.dtsi` (estados de pino genéricos: blsp uart, wcnss,
  cci, pdm...), série inicial MSM8917/PM8937/Redmi 5A de 2024-10
  (Otto Pflüger / Barnabás Czémán).
- **SDM439:** não achei `pinctrl-sdm439.c`, compatible
  `qcom,sdm439-pinctrl` nem `sdm439.dtsi` no mainline. O SDM439 é o
  elo tardio da família (GCC dele só foi proposto em 2025-11, série
  "Add Global Clock Controller for MSM8940 and SDM439"). A hipótese
  de trabalho — **NÃO VERIFICADA** — é TLMM igual/compatível com o
  8937 (downstream Samsung usa `qcom,msm8937-pinctrl`, segundo o
  plano), reusando a tabela do `pinctrl-msm8917.c` com compatible
  próprio ou fallback. Isso precisa ser conferido pino a pino contra
  o DTB stock / downstream 4.9 antes de confiar: número de GPIOs,
  funções por pino (mux), pinos especiais SDC/QDSD e offsets de
  registrador podem diferir em detalhes que só aparecem como
  periférico morto (touch, SD, UART) no bring-up.

### O que o 5.10 ACK já tem (verificado local)
- `drivers/pinctrl/qcom/pinctrl-msm.c` (1498 linhas) +
  `pinctrl-msm.h`: core completo. `struct msm_pinctrl_soc_data`
  (pins/npins, functions/nfunctions, groups/ngroups, ngpios,
  wakeirq_map...), `struct msm_pingroup` (mux/ctl/io/intr regs),
  `msm_pinctrl_probe(pdev, soc_data)`. É exatamente a API que um
  arquivo de tabela tipo `pinctrl-msm8916.c` (997 linhas, presente)
  consome — o 8917 é o mesmo formato.
- Presentes: 8916, 8976, 8994/96/98, sdm660, sdm845, spmi-gpio/mpp,
  ssbi-gpio/mpp etc. **Ausentes:** msm8917, msm8953 (o 8953 só entrou
  no mainline no 5.11), qualquer sdm439/429.
- Bindings locais: só até `qcom,msm8916-pinctrl.txt` na família;
  falta o YAML do 8917 (documentação, não bloqueia boot).
- PMIC GPIO/MPP via SPMI: `pinctrl-spmi-gpio.c` local já conhece
  `qcom,pm8916-gpio` (4) e `qcom,pm8937-gpio` (8, com buracos em
  3/4/6) — curioso, PM8937 já estava lá; **PM8953 não**. Contagem de
  GPIO/MPP do PM8953: **NÃO VERIFICADO** aqui, tirar do DTB stock.
  Idem `pinctrl-spmi-mpp.c` (só pm8916 local).

### Drift de API pinctrl (mainline → 5.10)
Baixo. O arquivo de tabela é quase só dados (`msm_function[]`,
`msm_pingroup[]`, `msm_pinctrl_soc_data`, probe de 3 linhas).
Pontos de atrito esperados ao portar o arquivo atual:
- Kconfig: mainline usa `Kconfig.msm` fatiado e defaults novos;
  no 5.10 entra no `drivers/pinctrl/qcom/Kconfig` único, no molde do
  `PINCTRL_MSM8916` (linha 116 local), + linha no Makefile.
- Campos novos eventuais em `msm_pinctrl_soc_data`/`msm_pingroup`
  pós-5.10 (ex.: `reserved_gpios`, `egpio_func`, tiles/reg_read/
  reg_write customizados que drivers mais novos usam): se o
  `pinctrl-msm8917.c` atual usar algum, ou se backporta o campo no
  core ou se adapta a tabela. **Não verificado campo a campo** (sem
  clone); conferir no ato do backport comparando com o `.h` local.
- `pinmux_ops.strict` e afins são do core, não da tabela — não
  portar junto; o core 5.10 fica como está.

**Esforço estimado:** copiar arquivo + Kconfig/Makefile + compatible
= horas. O trabalho de verdade é validar a tabela contra o SDM439
stock.

---

## 2. Regulators: RPM-SMD + SPMI (+ o `qcom-rpm` que não interessa)

Três drivers com nome parecido, só dois importam:
- `drivers/regulator/qcom_rpm-regulator.c` — RPM via SSBI, PMICs
  velhos (pm8018/pm8058/pm8901/pm8921/smb208 no 5.10 local).
  **Irrelevante pro A01.** Não confundir.
- `drivers/regulator/qcom_smd-regulator.c` — **o RPM-SMD de
  verdade**: votos ao firmware RPM via SMD/rpmsg; é quem controla
  os rails do PMIC no dia a dia (SMPS+LDO).
- `drivers/regulator/qcom_spmi-regulator.c` — acesso SPMI direto,
  usado sobretudo pros rails APC (S5/S6, SAW/CPR) e leitura de
  tensão real; o resto normalmente fica com o RPM.

### Mainline
- PM8937 entrou nos dois em 2023-11 (Dang Huynh): SMD =
  `qcom,rpm-pm8937-regulators`, 6 SMPS (2 via SPMI) + 23 LDO
  (s1–s4, l1–l23 no binding); SPMI = 4 HFSMPS + 2 FTSMPS2.5 (APC) +
  23 LDO. PM8937 é o PMIC dos boards 8917/8937/8940 — **não é o do
  A01**.
- Binding atual: `qcom,smd-rpm-regulator.yaml` lista pm8937 e
  pm8953 entre os compatibles; nó regulator é filho do nó RPM, que é
  filho do SMD.

### O que o 5.10 ACK já tem (verificado local)
- `qcom_smd-regulator.c`: compatibles pm8841, **pm8916, pm8941,
  pm8950, pm8953**, pm8994, pm8998, pm660/l, mp5496. A tabela
  `rpm_pm8953_regulators[]` está completa: s1–s7 (SMPA; s5/s6
  FTSMPS2.5 = APC) + l1–l23 (LDOA, com os `vdd_l*` de agrupamento).
  **Ou seja: pro PM8953 do A01, a tabela SMD já existe no 5.10 —
  zero backport aqui.** Falta só o PM8937, que não precisamos
  (só traria se um dia mirar board 8917/8937 de verdade).
- `qcom_spmi-regulator.c`: pm8916, pm8941, **pm8950**, pm8994,
  pm660/l. **Falta PM8953** (e PM8937). Como S5/S6 APC do PM8953 são
  FTSMPS2.5 igual ao PM8950 (a própria tabela SMD reusa
  `pm8950_ftsmps2p5`), a hipótese é tabela SPMI PM8953 ≈ PM8950 com
  contagens de LDO ajustadas — **NÃO VERIFICADO**; conferir contra
  datasheet/DTB stock (endereços SPMI por regulator) antes de
  reusar. Sem SPMI regulator, perde-se CPR/SAW fino do APC e leitura
  de tensão; o boot mínimo provavelmente vive sem (RPM segura os
  rails), mas cpufreq com scaling de tensão precisa disso ou do
  RPMPD (abaixo).
- Transporte: `drivers/soc/qcom/smd-rpm.c` presente, mas a tabela de
  compatibles local para em `qcom,rpm-msm8916/8936/8974/8976/8994/
  8996/8998/sdm660/qcs404/apq8084/ipq6018`. **Não há
  `qcom,rpm-msm8937`, `qcom,rpm-msm8953` nem sdm439** — sem isso o
  nó RPM não faz probe e nem regulator SMD nem RPMPD funcionam.
  Upstream, MSM8953 ganhou compatible de smd-rpm na leva do 5.16
  ("base RPM support for MSM8953 and QCM2290"). O conserto é 1 linha
  de compatible (o driver é genérico, canal rpmsg do RPM), mas o
  nome exato a usar no DTS nosso é decisão nossa no monolítico —
  pode ser `qcom,rpm-sdm439` inventado + linha no driver, ou reusar
  um existente. Pré-requisito fora do escopo: SMD/rpmsg + SMEM
  funcionando (outra frente do degrau 1).

### Drift de API regulators
Quase nulo pras tabelas: `rpm_regulator_data[]` e a estrutura do
`qcom_spmi` mudaram pouco; o commit upstream do PM8937 foi
"+34 linhas, 1 arquivo" em cada driver — esse é o tamanho típico.
Mudanças posteriores (ex.: "Keep one rpm handle for all vregs",
2024-01) são internas e **não** precisam vir junto.

---

## 3. RPMPD (power domains VDDCX/VDDMX via RPM)

### Mainline
- Driver hoje em `drivers/pmdomain/qcom/rpmpd.c` (mudou de
  `drivers/soc/qcom/` em 2023-07). Modela VDDCX/VDDMX como genpd com
  performance state (nível de tensão votado ao RPM, chave `vlvl`).
- **MSM8917/MSM8937/QM215: 2023-10** (Otto Pflüger, entrou no 6.7).
  8917/8937: VDDCX = **SMPA2** e VDDMX = **LDOA3 do PM8937**, modo
  voltage-level; `qcom,msm8937-rpmpd` usa `qcom,msm8917-rpmpd` como
  fallback ("no known differences"). QM215 difere (PM8916, SMPA1/
  LDOA2) e tem desc próprio — prova de que o desc é função do
  **par SoC+PMIC**, não só do SoC.
- **MSM8953: 2021-09** (Vladimir Lypak, leva do 5.16, +24 linhas) —
  é este o modelo pro A01, por ser PM8953. No PM8953, S7 é o rail
  VDDMX (datasheet) e os rails de core/modem são S1/S2; os IDs
  exatos SMPA/LDOA do desc 8953 **não foram lidos aqui** (sem clone)
  — pegar do commit upstream no ato, não chutar.
- SDM439: nenhum `qcom,sdm439-rpmpd` encontrado. **NÃO VERIFICADO**
  se o firmware RPM do SDM439 espera os mesmos resource IDs do
  MSM8953; validar contra downstream 4.9 (nós `rpm`/`power` do DTB
  stock) antes de votar nível em rail errado.

### O que o 5.10 ACK já tem (verificado local)
- `drivers/soc/qcom/rpmpd.c` completo e funcional: macros
  `DEFINE_RPMPD_PAIR/CORNER/LEVEL/VFC/VFL`, envio SMD active/sleep,
  `set_performance_state`, probe genpd onecell. Descs presentes:
  msm8976 (VDDCX=SMPA2, VDDMX=SMPA6, level), msm8996, msm8998,
  qcs404. **Faltam 8917/8937, 8953, sdm439.**
- `include/dt-bindings/power/qcom-rpmpd.h` local: índices até
  qcs404 + níveis `RPM_SMD_LEVEL_*` (RETENTION 16 … TURBO_HIGH 448,
  BINNING 512) — os níveis que o desc novo usa já existem.
- Binding `qcom,rpmpd.yaml` presente.

### Drift de API RPMPD
Pequeno e conhecido:
- Caminho do arquivo mudou (soc/qcom → pmdomain/qcom): no backport,
  **ficar no caminho 5.10** (`drivers/soc/qcom/rpmpd.c`,
  `CONFIG_QCOM_RPMPD` linha 131 do Kconfig local) e só somar o desc
  + compatible + índices no header. Não mover de diretório.
- Upstream removeu `opp_to_performance_state` do rpmpd/rpmhpd em
  2023 (genpd passou a resolver sozinho); no 5.10 o callback ainda
  existe e é setado no probe local. Desc novo não encosta nisso —
  zero atrito.
- Ou seja: backport = ~25–35 linhas de tabela (tamanho dos commits
  8953/8917 upstream) + 2–6 defines no header.

**Cuidado de bring-up:** RPMPD errado não é cosmético — votar
`vlvl` no SMPA errado mexe em tensão de rail real via firmware.
Ordem segura: boot mínimo **sem** consumidores de power-domain
(genpd presente mas ninguém votando, ou nem compilar), validar IDs
contra DTB stock, só depois ligar cpufreq/GPU com performance state.

---

## 4. TSENS (thermal)

### Mainline
- **MSM8937/8917: 2024-12** (Barnabás Czémán, commit upstream
  `e2ffb6c3a40e`, série msm8917 v6): "tsens v1.4 block found in
  MSM8937 and MSM8917", diff pequeno (3 arquivos, +18/−8 na versão
  que entrou). Ou seja, reusa a máquina v1 existente com um
  `data_8937` próprio (calibração/slopes/num_sensors).
- Contexto: `qcom,tsens-v1` genérico nasceu pro QCS404 (v1.4, 10
  sensores); MSM8956/8976 são v1 com 11 sensores e calibração
  própria (`calibrate_8976`, qfprom). O 8937 cair na família v1.4
  sugere calibração tipo v1 genérica — detalhe **não lido** aqui.
- SDM439: nenhum compatible próprio encontrado. Número de sensores,
  slopes e layout de calibração qfprom do SDM439: **NÃO
  VERIFICADO**. Hipótese: mesmo bloco v1.4 do 8937; validar contra
  downstream (nó tsens do DTB stock: `qcom,sensors`, endereços
  SROT/TM, thermal zones).

### O que o 5.10 ACK já tem (verificado local)
- `drivers/thermal/qcom/`: `tsens.c`, `tsens.h`, `tsens-v0_1.c`
  (8916/8939), `tsens-v1.c` (8956/8976, 11 sensores, + genérico
  `data_tsens_v1`), `tsens-v2.c`, `tsens-8960.c`,
  `qcom-spmi-temp-alarm.c`. Compatibles locais: msm8916, msm8939,
  msm8956, msm8960, msm8974, msm8976, msm8996, `qcom,tsens-v1`,
  `qcom,tsens-v2`. **Falta msm8917/8937/sdm439.**
- Atalho tentador e perigoso: declarar o nó como `qcom,tsens-v1`
  genérico com `#qcom,sensors` no DTS. Pode até fazer probe, mas
  slope/calibração errados = temperatura mentirosa alimentando
  thermal zones (throttle fantasma ou, pior, proteção que não
  dispara). Só como experimento descartável, nunca como estado
  final — o certo é portar o `data_8937` upstream (diff pequeno).
- Pré-requisitos: qfprom/nvmem pra calibração (nó `calib`), clocks
  do bloco, thermal zones no DTS. Sem thermal zone, TSENS é só
  leitura via hwmon/thermal sysfs — suficiente pro boot mínimo.

### Drift de API TSENS
Baixo pro diff do 8937 (ele foi feito sobre a mesma estrutura
`tsens_plat_data`/`tsens_ops`/`tsens_features` que o 5.10 já tem).
Não trazer junto as limpezas posteriores (validação de
`#qcom,sensors`, leitura atômica com retry de 2026 etc.) — são
melhorias ortogonais; se um dia quiser, vêm depois, separadas.

---

## 5. Resumo do que falta pro SDM439 especificamente (vs 8917/8937)

1. **Nenhum dos três subsistemas tem suporte SDM439 nomeado no
   mainline** (sem compatible sdm439 em pinctrl/rpmpd/tsens/smd-rpm
   encontrado). Tudo é "reusar o parente e validar".
2. **Pinctrl:** parente = 8917/8937 (mesmo arquivo). Validar tabela
   de pinos/funções contra DTB stock; downstream chamar de
   `msm8937-pinctrl` é bom sinal, não prova.
3. **Regulators:** parente = **MSM8953/PM8953**, não PM8937. SMD já
   está no 5.10; falta SPMI PM8953 e o compatible do smd-rpm.
   PMI632 (charger/fuel gauge) é outra frente (degrau 4 do plano),
   não entra aqui.
4. **RPMPD:** parente = MSM8953 (PM8953). **Não** copiar o desc
   8917 (SMPA2/LDOA3 do PM8937) — rails diferentes. Validar IDs no
   DTB stock antes de qualquer voto.
5. **TSENS:** parente = 8937 v1.4. Validar nº de sensores/slopes/
   calibração; não confiar no genérico `tsens-v1` como final.
6. **DTS é onde tudo se amarra:** nó tlmm + pins, nó smd→rpm→
   {regulators, rpmpd}, nó tsens + thermal zones, PM8953 SPMI
   (gpio/mpp/regulators/pwm/pon). Os drivers são a parte fácil;
   endereços/IRQs/tensões saem do DTB stock, como o plano já diz.

## 6. Ordem sugerida dentro do degrau 1 (esta frente)

1. `pinctrl-msm8917.c` + Kconfig/Makefile (compatible
   `qcom,msm8917-pinctrl` e, se validar, alias sdm439) — destrava
   GPIO/UART/SD/touch.
2. Compatible smd-rpm (1 linha) + nó RPM no DTS → regulators
   PM8953 SMD que **já existem** passam a existir de verdade.
3. TSENS `data_8937` portado (diff pequeno) — leitura térmica cedo,
   antes de qualquer OC/cpufreq agressivo.
4. RPMPD desc estilo MSM8953, **sem consumidores** no primeiro
   boot; ligar performance state só com IDs validados.
5. SPMI regulator PM8953 + spmi-gpio/mpp PM8953 quando cpufreq/CPR
   e periféricos do PMIC entrarem.

## Fontes

- Plano local: `~/workspace/a01-kernel-510-gki/PLANO-510.md`
- Árvore local 5.10.276: `common-android13-5.10/` —
  `drivers/pinctrl/qcom/{pinctrl-msm.c,pinctrl-msm.h,pinctrl-msm8916.c,Kconfig}`,
  `drivers/regulator/{qcom_smd-regulator.c,qcom_spmi-regulator.c,qcom_rpm-regulator.c}`,
  `drivers/soc/qcom/{rpmpd.c,smd-rpm.c}`,
  `drivers/thermal/qcom/{tsens.c,tsens-v1.c}`,
  `include/dt-bindings/power/qcom-rpmpd.h` (leitura direta)
- Pinctrl 8917 Kconfig/mainline:
  https://lore-kernel.gnuweeb.org/linux-arm-msm/20261122-b4-qcom-kconfig-unify-pinctrl-v1-2-f0068f161636@oss.qualcomm.com/T/
- DTS inicial MSM8917:
  https://patchwork.kernel.org/project/linux-pm/patch/20241019-msm8917-v1-12-f1f3ca1d88e5@mainlining.org/
- RPMPD 8917/8937/QM215 (2023-10, Otto Pflüger):
  https://git.ti.com/cgit/ti-linux-kernel/ti-linux-kernel/atom/include/dt-bindings/power/qcom-rpmpd.h?h=linux-master
- RPMPD MSM8953 + smd-rpm MSM8953 (leva 5.16):
  https://git.ti.com/cgit/ti-linux-kernel/ti-linux-kernel/log/drivers/soc/qcom/rpmpd.c?h=11.00.09&showmsg=1
- Regulator PM8937 SMD/SPMI (2023-11, Dang Huynh):
  https://git.ti.com/cgit/ti-linux-kernel/ti-linux-kernel/log/drivers/regulator/qcom_smd-regulator.c?h=linux-master&id=c154a8446bb75d541a23d040bbfcb8664328d972&showmsg=1
- Binding smd-rpm-regulator (pm8937/pm8953):
  https://mjmwired.net/kernel/Documentation/devicetree/bindings/regulator/qcom,smd-rpm-regulator.yaml
- TSENS MSM8937 v1.4 (2024-12, Barnabás Czémán, `e2ffb6c3a40e`):
  https://git.ti.com/cgit/ti-linux-kernel/ti-linux-kernel/log/drivers/thermal/qcom?h=ti-android-linux-6.6.y&showmsg=1
- GCC SDM439 proposto 2025-11:
  https://lore.kernel.org/linux-clk/?t=20251117202531
- A01 experimental (PM8953/PMI632):
  https://github.com/cheipstudio-cmyk/cheip-os/issues/264
