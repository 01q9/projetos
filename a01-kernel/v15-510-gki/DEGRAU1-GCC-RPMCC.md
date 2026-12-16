# Degrau 1 — cola de clocks SDM439/MSM8937: GCC + RPMCC (pesquisa, somente leitura)

Data: 2026-12-15. Base de destino: `common-android13-5.10/` (ACK
`android13-5.10`, Makefile 5.10.276; plano em `PLANO-510.md`).
Nada foi compilado, nada na árvore ACK foi tocado, nada foi flashado.

## 0. Método e limitação importante

- Tentou-se clone leve em `research-msm89x7/linux`:
  `git clone --depth 1 --filter=blob:none --sparse --branch msm89x7/7.1.3`
  (15 MB em disco, só os 22 arquivos de topo do sparse inicial).
- **Esse conteúdo falhou numa checagem de risco de execução do runtime.**
  Por isso ele **não foi usado**: nenhum comando git foi rodado dentro dele,
  o sparse-checkout dos diretórios de interesse não foi feito, e nenhum
  arquivo dele foi copiado/executado. Ele está parado em
  `research-msm89x7/linux/` só como resíduo; apagar ou reaproveitar exige
  decisão explícita (ver §7).
- O inventário abaixo vem, portanto, de: (a) `git ls-remote` no repo
  (branches/HEAD, sem baixar conteúdo), (b) web — lore/LWN das séries que
  criaram esse suporte upstream, bindings YAML publicados (kernel 7.3) e
  índice DeepWiki do fork, e (c) leitura local da árvore ACK 5.10
  (grep/ls, sem modificar).
- Consequência: nomes de arquivo, compatibles, Kconfig e bindings estão
  bem ancorados; **o conteúdo linha-a-linha de `gcc-msm8917.c` na branch
  7.1.3 do fork não foi lido**. Onde algo depende disso, está marcado
  "confirmar no arquivo".

## 1. A árvore msm89x7-mainline

Repo: `github.com/msm89x7-mainline/linux` (fork comunitário que acompanha
o mainline e prepara suporte MSM8916/8929/8939 e MSM8917/8937/8940/
SDM429/SDM439/QM215 pra upstream/postmarketOS).

Branches relevantes vistas via `ls-remote` em 2026-12-15:

| Branch | HEAD (ls-remote) | Nota |
|---|---|---|
| `msm89x7/7.1.3` | `ff52314fba7f37c54a1d859572ead3784be6e241` | **default do repo** (HEAD aponta pra ela) |
| `msm89x7/7.0.9` / `7.0.2` | `a9a03a47…` / `74298705…` | linha 7.0 |
| `msm89x7/6.19.5`, `6.19.3`, `6.17.8`, `6.16.3`, `6.15.7`, `6.14`, `6.13.6`… | vários | snapshots por versão |
| `barni2000/6.14-sdm439` | `ce300c98…` | branch temática SDM439 (autor das séries MSM8937/SDM439) |
| `barni2000/7.1-develop`, `barni2000/msm89x7/7.3-develop` | `6e9957ed…`, `31314caf…` | desenvolvimento |
| `BartlomiejLitwin/msm89x7/7.1.3`, `kadir1243/msm89x7/7.1.3` | `94026427…`, `95eed636…` | forks pessoais da mesma base |

- Data/autor do último commit de `msm89x7/7.1.3`: **não verificado**
  (`ls-remote` não dá data; o clone não pôde ser inspecionado).
- Ponto-chave: quase toda a cola de clocks **já é upstream**, não é
  invenção do fork. O fork é útil como fonte única e atual (7.1.3) e por
  DTS de aparelhos, mas o backport pode mirar nos arquivos upstream
  equivalentes. Linha do tempo (lore/LWN):
  - MSM8917 GCC+pinctrl+DTS: série de 2024-10 (Barnabás Czémán), entrou
    no mainline na janela 6.13/6.14 (confirmar versão exata).
  - MSM8937: série v5 de 2025-04-21 estendendo `gcc-msm8917.c`
    (+617 linhas) e `pinctrl-msm8917.c`; merge em `clk-for-6.18`
    (pull de 2025-10).
  - RPMPD MSM8917/MSM8937/QM215: 2023-10 (Otto Pflüger), VDDCX/VDDMX em
    modo voltage-level; `qcom,msm8937-rpmpd` com fallback
    `qcom,msm8917-rpmpd`.
  - RPMCC MSM8917/MSM8937/MSM8940: compatibles e tabelas em
    `clk-smd-rpm.c` (commits "smd-rpm: Add clocks for MSM8937/MSM8940").
  - **MSM8940 + SDM439 GCC: série v2 de 2025-11-17/18** (Daniil Titov +
    Barnabás Czémán), pull de 2026-02-14 pra janela 6.20 — é o elo mais
    tardio, como o plano já dizia. Ou seja: na branch 7.1.3 o SDM439 já
    tem GCC; em qualquer mainline ≤6.19, não.
  - Ajustes recentes: reset MDSS faltante MSM8917/MSM8937 (2025-11),
    remoção de `ALWAYS_ON` do `cpp_gdsc` MSM8917/MSM8953 (2025-11),
    Kconfig `MSM_GCC_8917` com `default ARCH_QCOM` proposto 2026-11-23.

## 2. Inventário de arquivos (o que trazer / onde mora)

### 2.1 GCC — um driver só, estendido

**Não existe `gcc-sdm439.c` nem `gcc-msm8937.c`.** É o
`gcc-msm8917.c` estendido, um arquivo cobrindo a família inteira:

| Arquivo | Papel |
|---|---|
| `drivers/clk/qcom/gcc-msm8917.c` | Driver único MSM8909(?)/8917/8937/8940/QM215/SDM439; tabelas de PLL/RCG/branch/GDSC/reset por SoC, `of_device_id` com um compatible por SoC apontando pra `qcom_cc_desc` próprio. ~3,5 mil linhas já na era 8917 (índice do fork), maior depois de 8937/8940/439 — tamanho atual confirmar no arquivo |
| `drivers/clk/qcom/Kconfig` (trecho) | `config MSM_GCC_8917`, tristate "MSM89(17/37/40)/QM215/SDM439 Global Clock Controller", `depends on ARM64 \|\| COMPILE_TEST`, `select QCOM_GDSC` |
| `drivers/clk/qcom/Makefile` (trecho) | `obj-$(CONFIG_MSM_GCC_8917) += gcc-msm8917.o` |
| `include/dt-bindings/clock/qcom,gcc-msm8917.h` | IDs de clock/reset/GDSC base da família (consumidos pelo DTS: `GCC_SDCC1_APPS_CLK`, `GCC_MSS_BCR` etc.) |
| `include/dt-bindings/clock/qcom,gcc-msm8953.h` | IDs compartilhados com MSM8953; o binding de 8937/8940/439 referencia os dois headers |
| `include/dt-bindings/clock/qcom,gcc-msm8909.h` | IDs do MSM8909 (mesma binding do 8917/QM215) |
| `Documentation/devicetree/bindings/clock/qcom,gcc-msm8909.yaml` | Binding MSM8909/MSM8917/QM215: compatibles `qcom,gcc-msm8909`, `qcom,gcc-msm8917`, `qcom,gcc-qm215`; clocks `xo`, `sleep_clk`, `dsi0pll`, `dsi0pllbyte`; exige `#power-domain-cells` |
| `Documentation/devicetree/bindings/clock/qcom,gcc-msm8953.yaml` | Binding **MSM8937/MSM8940/MSM8953/SDM439**: compatibles `qcom,gcc-msm8937`, `qcom,gcc-msm8940`, `qcom,gcc-msm8953`, `qcom,gcc-sdm439`; clocks `xo`, `sleep`, `dsi0pll`, `dsi0pllbyte`, `dsi1pll`, `dsi1pllbyte` (6 pais); exemplo: `reg = <0x01800000 0x80000>`, `xo` vindo de `<&rpmcc RPM_SMD_XO_CLK_SRC>` |

Notas de DTS que saem do binding (valem pro A01):

- GCC em `0x01800000`, janela `0x80000`, `#clock-cells/#reset-cells/
  #power-domain-cells = <1>` — o GCC também é reset-controller e
  provedor de GDSC (power-domains), não só clocks.
- Pai `xo` **não é** `xo_board` fixed-clock: é o XO do RPMCC
  (`RPM_SMD_XO_CLK_SRC`). Isso cria dependência de probe GCC→RPMCC→SMD-RPM
  (ver §5, ordem). `sleep` é o sleep_clk 32,768 kHz.
- Pais `dsi0pll/dsi0pllbyte/dsi1pll/dsi1pllbyte` vêm da DSI PHY. Sem
  display/PHY no bring-up, o DTS precisa decidir: stub fixed-clock,
  PHY presente mas desligada, ou omitir e aceitar pai órfão nos RCGs de
  display (o common clk tolera pai não resolvido até alguém pedir rate;
  confirmar comportamento no 5.10 antes de assumir).
- A01 é SDM439: compatible alvo é **`qcom,gcc-sdm439`**, com a tabela
  SDM439 do `gcc-msm8917.c` — não reusar a tabela MSM8937 "porque é
  parecido" sem conferir clock a clock (o próprio upstream fez série
  separada pra 8940 e outra pra 439).

### 2.2 RPMCC — tabelas dentro do clk-smd-rpm existente

Também não há arquivo novo: é extensão do driver SMD-RPM que o 5.10 já tem.

| Arquivo | Papel |
|---|---|
| `drivers/clk/qcom/clk-smd-rpm.c` | Tabelas `rpm_clk_msm8917`, `rpm_clk_msm8937`, `rpm_clk_msm8940` (nomes confirmar no arquivo) + entradas no `of_device_id`: `qcom,rpmcc-msm8917`, `qcom,rpmcc-msm8937`, `qcom,rpmcc-msm8940`, sempre com fallback `qcom,rpmcc` no DTS |
| `include/dt-bindings/clock/qcom,rpmcc.h` | Enumeradores `RPM_SMD_*_CLK_SRC` em pares FOO/FOO_A (active vs. sleep); já existe no 5.10, pode precisar de IDs novos |
| `Documentation/devicetree/bindings/clock/qcom,rpmcc.yaml` | No 5.10 ainda é `qcom,rpmcc.txt`; a versão YAML lista `qcom,rpmcc-msm8917/-msm8937/-msm8940/-msm8953/-sdm429`, pai `xo` obrigatório, nó filho de `rpm-requests` (`qcom,smd-rpm`) |
| `drivers/soc/qcom/smd-rpm.c` | Transporte: compatible do nó pai, ex. `qcom,rpm-msm8917`/`qcom,rpm-msm8937` + `qcom,smd-rpm` (confirmar quais existem pra 8937/439) |
| `include/linux/soc/qcom/smd-rpm.h` | API `qcom_rpm_smd_write()` e constantes de recurso; no 5.10 já existe, mas com menos constantes |

⚠️ **Não há `qcom,rpmcc-sdm439` no binding publicado (7.3)** — a lista
para em `msm8940`/`sdm429`. Hipóteses, a confirmar no DTS do fork:
(a) SDM439 usa `qcom,rpmcc-msm8940` (fallback de fato), (b) usa
`qcom,rpmcc-sdm429`, ou (c) o fork tem compatible próprio ainda não
upstream. Isso é **pergunta aberta nº 1** do backport, porque define qual
tabela de clocks RPM o A01 usa (XO, PCNoC/CNoC, QDSS, etc.). O mesmo vale
pro compatible do nó `smd-rpm` pai e do RPMPD (abaixo).

### 2.3 RPMPD e vizinhos (cola adjacente, necessária pro probe)

| Arquivo | Papel / estado |
|---|---|
| `drivers/pmdomain/qcom/rpmpd.c` (upstream moderno) | No 5.10 mora em `drivers/soc/qcom/rpmpd.c`. Tabelas MSM8917/MSM8937/QM215 (VDDCX/VDDMX) entraram em 2023-10; SDM439 não apareceu nas buscas — provavelmente fallback `qcom,msm8937-rpmpd` ou `qcom,msm8917-rpmpd` (confirmar) |
| `include/dt-bindings/power/qcom-rpmpd.h` | `MSM8917_VDDCX/VDDMX`, `MSM8937_VDDCX/VDDMX` (aliases), `QM215_*`; níveis `RPMH_REGULATOR_LEVEL_*`. No 5.10 o header só tem 8976/8996/8998/QCS404 |
| `Documentation/devicetree/bindings/power/qcom,rpmpd.yaml` | No 5.10 é `.txt` sem os compatibles da família |
| `drivers/clk/qcom/gdsc.c` + `gdsc.h` | GDSCs do GCC (cpp, venus, etc.); já existe no 5.10, drift pequeno (ver §4) |
| `drivers/interconnect/qcom/icc-rpm.c`, `icc-rpm-clocks.c`, `msm8916.c`… | **Drift estrutural**: desde 2023 os bus clocks do RPM saíram do `clk-smd-rpm` e viraram interconnect. No 5.10 não existe `icc-rpm.c` (só o `smd-rpm.c` antigo do interconnect). Ver §4.3 |
| `arch/arm64/boot/dts/qcom/msm8917.dtsi`, `msm8937.dtsi` | DTS de referência (8937.dtsi ~2.069 linhas já na série inicial); nós `gcc`, `rpmcc`, `rpmpd`, `sdhc_1: mmc@7824900` etc. |
| `arch/arm64/boot/dts/qcom/sdm439.dtsi` / `msm8940.dtsi` | **Existência não confirmada** nas buscas; o GCC 439 é upstream, mas DTS de SoC/aparelho SDM439 pode viver só no fork (branch `barni2000/6.14-sdm439` sugere trabalho em andamento) |
| CPU clocks (APCS/A53PLL) | Fora do GCC: no 5.10 há `apcs-msm8916.c` + `a53-pll.c` (`QCOM_CLK_APCS_MSM8916`, `QCOM_A53PLL`). Como 8937/439 (little+big A53) modelam cluster clocks/cpufreq upstream é frente separada — não assumir que o GCC resolve CPU |

### 2.4 O que o ACK 5.10 tem hoje (verificado localmente)

- `drivers/clk/qcom/`: tem `gcc-msm8916.c`, `gcc-msm8939.c`,
  `clk-smd-rpm.c`, `common.c/h`, `gdsc.c/h`, `clk-rcg2.c`,
  `clk-alpha-pll.c`, `clk-branch.c`, `reset.c` — e **zero** ocorrência
  de `msm8917|msm8937|msm8940|sdm439|qm215` em clk/dt-bindings/DTS/
  pmdomain/soc/interconnect (grep limpo, como o plano previa).
- `clk-smd-rpm.c` do 5.10: compatibles só até
  8916/8936/8974/8976/8992/8994/8996/8998/qcs404/sdm660.
- `drivers/soc/qcom/smd-rpm.c` do 5.10: `qcom,rpm-msm8916`,
  `qcom,rpm-msm8936`, … sem 8917/8937/439.
- `drivers/soc/qcom/rpmpd.c` do 5.10: só 8976/8996/8998/QCS404.
- Headers: `qcom,rpmcc.h` existe; `qcom,gcc-msm8917.h`,
  `qcom,gcc-msm8953.h`, `qcom,gcc-msm8909.h` **não** existem.
  `include/linux/clk/qcom.h` **não** existe (a API comum mora em
  `drivers/clk/qcom/common.h`).
- Bindings doc: `qcom,gcc.yaml` e `qcom,rpmcc.txt` existem;
  `qcom,gcc-msm8909.yaml`, `qcom,gcc-msm8953.yaml`, `qcom,rpmcc.yaml`
  não.

## 3. Símbolos Kconfig esperados (fragmento do degrau 1)

Novos (criar no backport):

```text
CONFIG_MSM_GCC_8917=y        # novo: gcc-msm8917.o (8917/8937/8940/QM215/SDM439)
```

Já existentes no 5.10, ligar `=y` (monolítico, sem módulo — GCC/RPMCC
precisam estar vivos antes do sdhci montar /data):

```text
CONFIG_ARCH_QCOM=y
CONFIG_COMMON_CLK_QCOM=y
CONFIG_QCOM_GDSC=y           # bool, select via MSM_GCC_8917; confirmar que o select basta
CONFIG_QCOM_CLK_SMD_RPM=y    # RPMCC; depends on QCOM_SMD_RPM, select QCOM_RPMCC
CONFIG_QCOM_RPMCC=y          # bool interno
CONFIG_QCOM_SMD_RPM=y        # transporte RPM (drivers/soc/qcom)
CONFIG_QCOM_RPMPD=y          # VDDCX/VDDMX (drivers/soc/qcom no 5.10)
CONFIG_INTERCONNECT_QCOM=y
CONFIG_INTERCONNECT_QCOM_SMD_RPM=y   # só se seguir o modelo 5.10 de bus clocks (ver §4.3)
# CONFIG_PINCTRL_MSM8917=y   # frente do pinctrl, fora deste documento
# CONFIG_QCOM_A53PLL=y / CONFIG_QCOM_CLK_APCS_MSM8916=y  # CPU clocks, frente separada
```

Dependências de infraestrutura que o DTS/probe vai cobrar e que precisam
estar no fragmento (conferir contra o `gki_defconfig` no degrau 0):
`CONFIG_QCOM_SMEM`, `CONFIG_QCOM_SMD`/`RPMSG_QCOM_SMD` (transporte do
smd-rpm), `CONFIG_PM_GENERIC_DOMAINS` (GDSC/RPMPD), `CONFIG_REGULATOR`
(GDSC supply), `CONFIG_RESET_CONTROLLER` (resets do GCC).

## 4. Drift de API 6.x/7.x → 5.10 ACK (o que adaptar)

A boa notícia: o desenho do driver qcom clk não mudou de forma. Um
`gcc-msmXXXX.c` moderno continua sendo tabelas estáticas +
`qcom_cc_desc` + `qcom_cc_probe()`. O drift é de detalhes — mas são
muitos detalhes num arquivo de ~4 mil linhas. Inventário:

### 4.1 Common clk / clk-provider

- `struct clk_init_data` com `parent_data`/`parent_hws`/`parent_names`:
  **já existe igual no 5.10**, inclusive `clk_parent_data.index`.
  A migração upstream pra `clk_parent_data` (2023) não é problema —
  o 5.10 já suporta; só conferir se o arquivo usa `.index` de um jeito
  que o clk core 5.10 resolve (fw_name vs. index).
- `core_initcall` + `platform_driver_register` manual (padrão dos GCC
  antigos, ex. `gcc-msm8939.c` do 5.10) vs. `module_platform_driver`/
  `builtin_platform_driver` nos modernos: trocar pelo padrão 5.10 pra
  garantir ordem de init antes dos consumidores built-in.
- `platform_driver.remove`: moderno é `void (*remove)(...)` (mudança
  6.11); no 5.10 é `int (*remove)(...)`. Se o arquivo tiver remove,
  ajustar assinatura/retorno. GCC normalmente nem tem remove.
- Helpers novos que podem aparecer e **não existem no 5.10** (confirmar
  grep no arquivo ao trazer): `devm_clk_hw_register` existe; já
  `clk_hw_register_fixed_rate` e cia. existem; desconfiar de
  `of_clk_add_hw_provider` (existe), `clk_hw_get_parent_by_index`
  (existe), e de qualquer `*_register_*` com sufixo novo. Regra: todo
  símbolo externo do arquivo tem que ser conferido contra o 5.10 —
  é uma passada de grep, não um redesign.
- Flags/ops novos de branch/RCG: o 5.10 tem `clk_branch_ops`,
  `clk_branch2_ops`, `clk_rcg2_ops`, `clk_rcg2_floor_ops`,
  `clk_rcg2_shared_ops`. Se o `gcc-msm8917.c` moderno usar ops
  posteriores (ex. variantes `*_cbc_*`, `clk_rcg2_mux_ops`, halt-check
  novos em `clk-branch.h` além de `BRANCH_HALT*` atuais), ou se traz a
  ops junto (mexendo em `clk-rcg2.c`/`clk-branch.c` compartilhados —
  risco pros outros GCC) ou se mapeia pra ops equivalente do 5.10
  clock a clock. **Confirmar quais ops o arquivo usa** é o item que
  mais pode inflar o backport.
- Alpha PLL: 5.10 tem `clk_alpha_pll_ops`, `_fixed`, `_huayra`,
  `_fabia`, `_trion`, `_lucid`. Ops posteriores (`_stromer`, `_pongo`,
  `_taycan`, `_zonda`…) não existem. Confirmar qual tipo os GPLLs do
  8917/8937/439 usam; se for um dos antigos, custo zero.
- `FREQ_TBL_*`/`PARENT_MAP_*` e macros de tabela: conferir existência
  no `clk-rcg.h` do 5.10; macros novas são baratas de trazer (header
  local), mas têm que ser trazidas conscientemente.

### 4.2 Infra qcom clk (common/gdsc/reset/regmap)

- `include/linux/clk/qcom.h`: upstream moveu `qcom_cc_desc`,
  `parent_map` etc. pra esse header público; no 5.10 mora em
  `drivers/clk/qcom/common.h`. Adaptação: trocar o `#include` no
  arquivo trazido (e não criar o header público, pra não divergir do
  resto da árvore).
- `struct qcom_cc_desc` do 5.10: `config/clks/num_clks/resets/
  num_resets/gdscs/num_gdscs/clk_hws/num_clk_hws`. Se o desc moderno
  tiver campo novo (ex. `clk_hws` já existe; desconfiar de campos
  pós-5.10), ou se ignora o campo ou se estende `common.c` — decidir
  caso a caso, preferindo ignorar.
- `qcom_cc_map()`/`qcom_cc_really_probe()`/`qcom_cc_probe()`: existem
  no 5.10 com essas assinaturas. `qcom_cc_register_board_clk()`/
  `qcom_cc_register_sleep_clk()` também — úteis se o probe moderno
  registrar xo/sleep por nome.
- GDSC: `struct gdsc` do 5.10 já tem `parent`, `pwrsts`, `flags`
  (`ALWAYS_ON`, `HW_CTRL`, `POLL_CFG_GDSCR`, `RETAIN_FF_ENABLE`,
  `NO_RET_PERIPH`…), `supply`. Drift provável é pequeno (flags novos
  ou `domain_name`); e lembrar o ajuste upstream de 2025-11 tirando
  `ALWAYS_ON` do `cpp_gdsc` — trazer a versão já corrigida.
- Reset: `qcom_reset_map`/`reset.c` existem; resets novos são só
  entradas na tabela + IDs no header dt-bindings.
- Regmap: `regmap_config` (`reg_bits/reg_stride/val_bits/max_register/
  fast_io`), `devm_regmap_init_mmio`, `regmap_update_bits_check`,
  `regmap_read_poll_timeout` — tudo presente no 5.10. Drift ~zero aqui.
  `devm_platform_ioremap_resource` também existe.
- `protected-clocks`: o `common.c` do 5.10 já suporta dropar clocks
  protegidos via DT — relevante se algum clock do SDM439 for TZ-owned.

### 4.3 RPMCC / SMD-RPM / interconnect — o drift estrutural

Este é o ponto que **não** é só trocar include:

1. No 5.10, os bus clocks do RPM (CNoC/PCNoC/SNoC etc.) são clocks
   registrados pelo `clk-smd-rpm.c`, e o interconnect antigo
   (`drivers/interconnect/qcom/smd-rpm.c`) vota através deles.
2. Em 2023 upstream separou: bus clocks saíram do RPMCC e o
   `drivers/interconnect/qcom/icc-rpm.c` passou a votar direto no RPM
   (`icc-rpm-clocks.c`), com `clk-smd-rpm.c` registrando só os clocks
   "de verdade" (XO, QDSS, IPA…) e fazendo o kickoff inicial.
3. Logo, as tabelas modernas `rpm_clk_msm8937/msm8940` **não têm** os
   bus clocks que o modelo 5.10 espera. Três caminhos:
   - **(A) Adaptar as tabelas ao modelo 5.10** (recomendado pro
     bring-up): trazer a tabela moderna e re-adicionar os bus clocks
     no estilo 5.10 (copiando o padrão de `rpm_clk_msm8916/8936`),
     mantendo o interconnect antigo. Menos código novo, comportamento
     conhecido, e o DTS não precisa de nós icc novos pra bootar.
   - **(B) Backportar o restructure icc-rpm inteiro**: `icc-rpm.c`,
     `icc-rpm-clocks.c`, mudanças em `smd-rpm` (soc+icc+clk), bindings
     de interconnect. É a "forma certa" moderna, mas é uma frente
     própria e mexe em drivers que hoje funcionam no 5.10.
   - **(C) Sem interconnect no bring-up**: RPMCC só com XO e clocks
     essenciais, bus clocks com voto fixo/always-on via tabela, e
     interconnect desligado até o boot mínimo existir. Provavelmente
     o caminho mais rápido pro degrau 2 (sdhci+USB), desde que o RPM
     não derrube os NoCs por falta de voto — **risco a validar**:
     o kickoff/`enable_scaling` do RPM precisa acontecer, senão o RPM
     assume 0 kHz e o SoC morre (comportamento documentado nas séries
     de 2023).
4. API do transporte: 5.10 expõe só `qcom_rpm_smd_write()`. O código
   moderno pode usar helpers posteriores (ex. escrita com ack,
   constantes de recurso novas em `smd-rpm.h`). Constantes são baratas;
   helper novo exige trazer a implementação em `drivers/soc/qcom/
   smd-rpm.c` junto.
5. `qcom,smd-rpm` binding/DTS: nó `rpm-requests` filho do SMD, com
   `clock-controller` (rpmcc) e `power-controller` (rpmpd) dentro.
   O DTS do A01 tem que reproduzir essa hierarquia; o DTB stock
   downstream (`qcom,rpm-smd`) não serve.

### 4.4 RPMPD

- Localização: moderno `drivers/pmdomain/qcom/rpmpd.c`, 5.10
  `drivers/soc/qcom/rpmpd.c` — trazer **só as tabelas** 8917/8937
  (+ fallback pro SDM439) pro arquivo do 5.10, não o arquivo inteiro.
- `struct rpmpd_desc`/níveis: conferir se a tabela moderna usa campos
  ou níveis (`RPMH_REGULATOR_LEVEL_*`) que o header do 5.10 não tem;
  níveis novos entram no `qcom-rpmpd.h` junto com os índices
  `MSM8917_/MSM8937_VDDCX/VDDMX`.
- GenPD: `pm_genpd_init` e cia. estáveis; drift baixo.

### 4.5 Bindings e DTS

- YAML vs. txt: trazer os `.yaml` novos é opcional pro boot (dtc não
  valida schema), mas barato e documenta o compatible. O que é
  obrigatório são os **headers** `qcom,gcc-msm8917.h`,
  `qcom,gcc-msm8953.h` (e possivelmente `qcom,gcc-msm8909.h`) e os IDs
  novos em `qcom,rpmcc.h`/`qcom-rpmpd.h` — DTS e driver têm que usar
  exatamente os mesmos números.
- IDs são ABI de DT: não renumerar nada ao adaptar. Se a tabela SDM439
  tiver buracos (clocks que não existem no 439), manter os buracos.
- DTS de referência: `msm8937.dtsi` upstream é o molde mais próximo;
  `msm8917.dtsi` ajuda nos nós comuns. Pro A01, minerar do DTB stock
  endereços/reserved-memory/GPIOs como o plano manda, mas com
  compatibles mainline (`qcom,gcc-sdm439`, `qcom,rpmcc-*`,
  `qcom,msm8937-rpmpd` ou o que se confirmar).

## 5. Plano de backport ordenado (só clocks; sem compilar nesta etapa)

Ordem pensada pra cada passo ser revisável isolado e o probe fechar
na sequência SMD-RPM → RPMCC → RPMPD → GCC → consumidores:

1. **Fechar as perguntas abertas** (§6) lendo, na fonte escolhida
   (fork 7.1.3 ou upstream ≥6.20): compatibles SDM439 de rpmcc/smd-rpm/
   rpmpd, existência de `sdm439.dtsi`, ops de RCG/branch/PLL usadas
   pelo `gcc-msm8917.c`, e campos do `qcom_cc_desc` moderno.
   Sem isso, qualquer arquivo trazido é chute.
2. **Headers dt-bindings** (sem código): `qcom,gcc-msm8917.h`,
   `qcom,gcc-msm8953.h`, IDs novos em `qcom,rpmcc.h` e
   `qcom-rpmpd.h`. Conferir colisão de IDs com o que o 5.10 já tem.
3. **Transporte SMD-RPM**: compatibles `qcom,rpm-msm8917/-msm8937`
   (e o do 439) em `drivers/soc/qcom/smd-rpm.c` + constantes novas em
   `include/linux/soc/qcom/smd-rpm.h` se as tabelas pedirem.
4. **RPMCC**: tabelas 8917/8937/8940 (a que o SDM439 usar) em
   `clk-smd-rpm.c`, adaptadas ao modelo 5.10 de bus clocks (caminho A
   ou C do §4.3), compatibles no `of_device_id`, garantindo
   `RPM_SMD_XO_CLK_SRC` e o kickoff de scaling.
5. **RPMPD**: tabelas VDDCX/VDDMX 8917/8937 (+fallback 439) em
   `drivers/soc/qcom/rpmpd.c`.
6. **GCC**: `gcc-msm8917.c` inteiro, com as adaptações do §4.1/4.2
   (include `common.h`, initcall, remove, ops faltantes mapeadas ou
   trazidas), Kconfig `MSM_GCC_8917` + Makefile. Manter as tabelas de
   todos os SoCs do arquivo (não podar 8917/8940) pra diff ficar
   rastreável contra a fonte.
7. **Bindings YAML** (documentação): `qcom,gcc-msm8909.yaml`,
   `qcom,gcc-msm8953.yaml`, atualização de `qcom,rpmcc.txt`→yaml se
   quiser; opcional pro boot.
8. **DTS mínimo do SoC** (frente do degrau 1/2, fora deste documento):
   nós `gcc@1800000` (`qcom,gcc-sdm439`), `rpmcc`, `rpmpd`, pais
   xo/sleep/dsi decididos, `sdhc_1` consumindo clocks do GCC.
9. **Fragmento Kconfig** com os símbolos do §3, tudo `=y`.
10. Só então compilar (degrau 0 destravado) e iterar nos erros de
    símbolo — a lista do §4 é o roteiro esperado desses erros.

## 6. Perguntas abertas (confirmar na fonte antes de codar)

1. SDM439 usa qual compatible/tabela de RPMCC? (`rpmcc-msm8940`?
   `rpmcc-sdm429`? próprio do fork?) Idem nó pai `qcom,rpm-*` e RPMPD.
2. Existe `sdm439.dtsi` (e aparelho SDM439) na branch 7.1.3 do fork,
   ou o suporte SDM439 é só GCC + binding, sem DTS de SoC?
3. Quais ops o `gcc-msm8917.c` atual usa (`clk_rcg2_*`, `clk_branch*`,
   `clk_alpha_pll_*`, macros `FREQ_TBL_*`) e quais faltam no 5.10?
4. O `qcom_cc_desc`/probe moderno usa algum campo/helper pós-5.10
   (ex. registro de clocks protegidos, `clk_hws` de outro jeito)?
5. Pais DSI do GCC no bring-up sem display: stub, PHY desligada ou
   omitir? E o `sleep`/`xo` vêm de fixed-clock + RPMCC como no
   binding, confirmado no DTS de referência?
6. CPU clocks 8937/439: APCS/A53PLL adaptado do 8916, ou modelo novo?
   (Frente separada, mas afeta cpufreq/OPP e o voto de VDDCX.)
7. Data/autor do HEAD `ff52314f…` de `msm89x7/7.1.3` e se há commits
   do fork sobre o upstream nos arquivos de clock (diff fork×upstream)
   — importa pra escolher a fonte do backport.

## 7. Resíduo local

- `research-msm89x7/linux/` (15 MB, sparse raso, só topo da árvore):
  criado nesta pesquisa e **não utilizado** por causa da checagem de
  risco de execução (§0). Não rodar git/build dentro dele sem decisão
  explícita da Lizi/coordenador. Se a decisão for descartar, é só
  apagar o diretório; se for usar como fonte, o caminho seguro é
  re-obter os arquivos específicos por outra via (web/upstream) e
  conferir hashes, em vez de confiar neste checkout.
- Árvore ACK: intacta (só leitura). Nenhum arquivo além deste foi
  criado/alterado nesta etapa.

## Fontes

- Plano local: `PLANO-510.md`; árvore ACK local
  `common-android13-5.10/` (grep/ls em `drivers/clk/qcom`,
  `drivers/soc/qcom`, `drivers/interconnect/qcom`,
  `include/dt-bindings/{clock,power}`, `include/linux/clk-provider.h`).
- `git ls-remote` em `github.com/msm89x7-mainline/linux` (branches/HEAD).
- LWN 1018348 (MSM8937 inicial, série v5 2025-04-21) e 1014291/1011612
  (versões anteriores da série); lore linux-clk 2025-11 (série
  MSM8940/SDM439 GCC v2, reset MDSS, `cpp_gdsc`); pull clk de
  2026-02-14 (MSM8940/SDM439 na janela 6.20); lore 2026-11-23
  (Kconfig `MSM_GCC_8917`); séries icc-rpm de 2023-06 (separação dos
  bus clocks); commit RPMPD MSM8917/MSM8937/QM215 de 2023-10.
- Bindings publicados (kernel 7.3): `qcom,gcc-msm8909.yaml`,
  `qcom,gcc-msm8953.yaml`, `qcom,rpmcc.yaml`.
- Índice do fork (DeepWiki `msm89x7-mainline/linux`): estrutura e
  tamanho aproximado de `gcc-msm8917.c`/`clk-smd-rpm.c` — usado só
  como índice, não como fonte de código.
