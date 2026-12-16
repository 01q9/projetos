# Degrau charging/fuel-gauge PMI632 + PM8953 — kernel 5.10 do A01

Pesquisa somente leitura, 2026-12-15. Nada compilado, nada flashado.
Plano de referência: `PLANO-510.md` (charging PMI632 = prioridade máxima
pós-boot). Árvores inspecionadas localmente:

- ACK: `common-android13-5.10/` (5.10.276, commit `3a8c2a131323`,
  branch `android13-5.10-lts`)
- Downstream Samsung/Qualcomm 4.9.227 do próprio A01:
  `~/workspace/a01-kernel-v13-clean-ksu-modern/kernel-src/` +
  `config-v13-final` (a config que boota no aparelho)

## Veredito honesto

**Não existe suporte pronto a charging/fuel-gauge do PMI632 em nenhuma
árvore que dê pra cherry-pickar limpo pro 5.10.** O quadro em
dezembro/2026:

- O charger do PMI632 é um **SMB5** e o fuel-gauge é um **QGauge (QG)**.
  No mainline, SMB5 só ganhou série pública em 2025–2026 (e só pra
  PM7250B/PM8150B, **sem PMI632/PM6150**), e o QG só ganhou série em
  novembro/2026 (essa sim com PMI632). Nenhuma das duas estava
  confirmada como merged no momento desta pesquisa — são séries em
  revisão no lore, testadas em hardware alheio (OnePlus 7T Pro/PM8150B,
  Motorola SM6115, Xiaomi Mi A3/SM6125).
- Na árvore ACK 5.10 local: **zero** ocorrência de `pmi632`, zero
  `qpnp` em `drivers/power/`, nenhum `qcom_smbx`/`qcom_qg`/`qcom_fg`.
  O único driver Qualcomm de power supply é o `qcom_smbb.c` (PM8941,
  geração antiga, inútil aqui).
- O caminho viável é **backport de duas séries upstream recentes**
  (`qcom_smbx` SMB2+SMB5 estendido pro PMI632 + `qcom_qg`) sobre a
  infraestrutura SPMI/regmap/nvmem/ADC que o 5.10 já tem — trabalho de
  adaptação de API e de validação elétrica, não de invenção de driver.
  A alternativa (transplantar o downstream 4.9) são ~20 mil linhas com
  dependências que o 5.10 não tem (pmic-voter, batterydata-lib,
  step-chg-jeita, qpnp-revid, extcon downstream) e bindings mortos.
- **PM8953 não carrega bateria.** Ele é o PMIC principal (reguladores
  via RPM/SMD, PON, RTC, GPIO/MPP, ADC, coincell, LPG/PWM). Quem
  carrega e mede é o companheiro PMI632. No downstream do SDM439 o
  bloco typec do PM8953 está até `status = "disabled"`
  (`sdm439-pmi632.dtsi`). Tratar PM8953 como problema de
  reguladores/PON, não de charging.

## O hardware, dividido

Do downstream 4.9 local (`arch/arm64/boot/dts/qcom/pmi632.dtsi`,
`pm8953.dtsi`, `sdm439-pmi632.dtsi`):

| Chip | SID SPMI | Papel |
|---|---|---|
| PM8953 | 0/1 (dois `qcom,spmi-pmic`) | Reguladores (RPM/SMD), PON (`qcom,qpnp-power-on`), RTC (`qcom,qpnp-rtc`), temp-alarm, coincell, MPP/GPIO, VADC/ADC-TM, LPG/PWM, typec (desabilitado no SDM439) |
| PMI632 | 2 e 3 | **Charger SMB5 + QGauge**, VADC-HC, ADC-TM, temp-alarm, GPIO, LPG, vibrator, flash, SDAM, BCL, PBS |

Blocos do PMI632 relevantes (SID 2, offsets SPMI do downstream):

- Charger `qcom,qpnp-smb5`, com sub-periféricos: `chgr@1000`,
  `dcdc@1100`, `batif@1200`, `usb@1300`, `typec@1500`, `misc@1600`,
  `schgm-flash@a600`, e o regulador `smb5_vbus` (OTG/VBUS).
  Propriedades downstream: `dpdm-supply = <&qusb_phy>` (BC1.2 via
  D+/D− do PHY), `qcom,auto-recharge-soc = <98>`, `qcom,sw-jeita-enable`,
  `qcom,step-charging-enable`, `qcom,thermal-mitigation`,
  `qcom,flash-disable-soc = <10>`, mitigação por die-temp e conector.
- Fuel-gauge `qcom,qpnp-qg`: `qgauge@4800` (IRQs batt-missing,
  vbat-low, vbat-empty, fifo-done, good-ocv), `qg-sdam@b100`
  (estado persistido do gauge), `qcom,qg-iterm-ma = <100>`,
  `qcom,hold-soc-while-full`, `qcom,linearize-soc`,
  `qcom,qg-vadc = <&pmi632_vadc>`.
- Apoio: `vadc-hc@3100` (canais incl. usb_in_i/v, typec_therm),
  `adc-tm@3500`, `temp-alarm@2400`, `gpio@c000`, `sdam@b600` (SID 2),
  BCL v5 `@3d00`, PBS `@7400`.
- Ligação USB no SDM439: `usb_otg` usa `vbus_otg-supply = <&smb5_vbus>`
  e `extcon = <&pmi632_charger>` — ou seja, **OTG/VBUS e detecção de
  cabo dependem do driver do charger**, não só a carga.
- Bateria: o `sdm439-pmi632.dtsi` de referência (QRD/MTP) inclui
  perfis `qg-batterydata-ascent-3450mah` e `mlp356477-2800mah` — são
  perfis de placa de referência Qualcomm, **não** o perfil Samsung do
  A01 (3000 mAh, carga nominal 5 W/5 V/1 A, micro-USB no SM-A015M).
  O perfil real (OCV, FCC, FV, JEITA) tem que sair do DTBO stock do
  aparelho, não desses arquivos.

Detalhe que muda o desenho: o A01 brasileiro é **micro-USB**, sem PD.
O downstream confirma: no `qpnp-smb5.c`, PMI632 tem
`pd_not_supported = true`, VCONN em modo hardware, e registro dedicado
de tipo de conector/micro-USB. O bloco typec@1500 existe no silício,
mas o caminho de carga do A01 é BC1.2 (DCP/SDP/CDP via APSD no
D+/D−), não USB-PD/TCPM. Isso simplifica (sem PD) e ao mesmo tempo
significa que o suporte typec mainline do PMI632 (pensado pra USB-C)
não resolve o A01 sozinho.

## Mainline: o que existe, quando entrou, o que cobre PMI632

| Driver mainline | Cobre | Entrou / estado | Serve pro PMI632? |
|---|---|---|---|
| `qcom_smbb.c` | SMBB do PM8941 | antigo, já no 5.10 | Não. Geração errada. |
| `smb347-charger.c` | Summit SMB345/347/358 (I2C) | antigo, já no 5.10 | Não. Apesar do nome, não é Qualcomm SMB nem SPMI. |
| `qcom_pmi8998_charger.c` → renomeado `qcom_smbx.c` (`CONFIG_CHARGER_QCOM_SMB2`) | SMB2: PMI8998, PM660 | Merge no **6.5** (2023, Caleb Connolly; APSD/BC1.2 + AICL, sem Quick Charge); rename pra `qcom_smbx` no **6.17** (2025) | Não direto: SMB2 ≠ SMB5. Mas é a base sobre a qual o SMB5 foi construído. |
| `qcom_smbx` + SMB5 | SMB5: **PM7250B, PM8150B** | Série original jun/2025; v4 pública em **ago/2026** (Robin Snyders/Casey Connolly), testada em OnePlus 7T Pro. Merge **não confirmado** nesta pesquisa. | Parcial: é o mesmo IP SMB5, mas a série **não inclui PMI632 nem PM6150** — compatibles novos são só `qcom,pm8150b-charger` e `qcom,pm7250b-charger` (fallback). Estender pro PMI632 é trabalho nosso (ver abaixo). |
| `qcom_qg.c` (`CONFIG_BATTERY_QCOM_QG`) | QGauge: **PMI632, PM6150** (binding), PM7250B/PM2250 citados | Série v1 em **12/nov/2026** (Val Packett/Marc Lainez), ~807 linhas. Testada em Motorola SM6115 e Xiaomi Mi A3 (SM6125, PMI632). Merge não confirmado. | **Sim, é o driver certo pro gauge.** Limitações declaradas: coulomb counting **não implementado** (SOC via OCV→capacidade com `power_supply_batinfo_ocv2cap`), `status` derivado só de `power_supply_am_i_supplied()` (diz "Charging" com USB plugado mesmo descarregando), `voltage_ocv` pode vir `-ENODATA`. |
| `qcom_fg_gen3` (série) | FG Gen3: PMI8998, PM660 | Série em dez/2026 | Não. É o gauge da geração SMB2, não o QG do PMI632. Não confundir os três: FG-gen3 (PMI8998/PM660), QG (PMI632/PM6150/PM7250B), FG-gen4/battmgr (gerações novas). |
| `qcom_battmgr` | PMIC GLINK battmgr (ADSP), SM8350+ | mainline moderno | Não. Não existe ADSP battmgr nessa geração; o A01 é pré-battmgr. |
| `qcom_smb1351` (série) | SMB1350/1351 I2C, charger paralelo | Série out–dez/2026 | Não. Chip I2C externo que o A01 não tem (o `CONFIG_SMB135X_CHARGER=y` do downstream é defconfig genérico, não evidência de chip na placa). |
| `qcom_usb_vbus-regulator` | VBUS/OTG: PM8150B; PMI632 adicionado jan/2024 | 5.10 só tem `qcom,pm8150b-vbus-reg` | Sim, com backport do compatible PMI632 (bloco `@1100`, mesmo DCDC do charger — atenção a quem escreve em qual registro). |
| `qcom-pmic-typec` | Type-C: PM8150B; PMI632 jan/2024 (RB2, sem PD) | 5.10 só tem `qcom,pm8150b-usb-typec` | Marginal no A01 micro-USB; relevante só se o bloco typec for usado pra detecção/orientação. Não é o caminho de carga. |

### PMI632 no mainline (fora charging)

O PMI632 entrou no mainline em **2023** pelo Fairphone 3 (SDM632):
série de maio/2023 de Luca Weiss adicionou `pmi632.dtsi`, GPIO
(`qcom,pmi632-gpio`, pinctrl-spmi-gpio, tag pinctrl-v6.4), LPG/RGB LED
e o compatible `qcom,pmi632` no mfd. Depois: typec + VBUS regulator
(jan/2024, RB2/SM6115), e já em 2026 séries de LCDB e flash/torch.
**Nenhum nó de charger ou fuel-gauge existiu no `pmi632.dtsi`
mainline até a série do `qcom_qg` (nov/2026)** — e mesmo ela só
adiciona o gauge; o charger SMB5 do PMI632 continua sem nó/driver
mainline. É exatamente o buraco que o postmarketOS/FP3 também tem
("anyone working on battery (fuel gauge and charger)?" no fórum do
FP3). O relato experimental no próprio A01 (cheip-os) confirma o
sintoma: "PMI632 bound on SPMI but exported no power-supply device;
Samsung uses qcom,qpnp-qg and qcom,qpnp-smb5 bindings".

### PM8953 no mainline

MSM8953+PM8953 entraram em 2022 (série de fev/2022; `msm8953.dtsi`
no 5.18 conforme o plano). Reguladores do PM8953 são via RPM/SMD
(`qcom,rpm-pm8953-regulators`) — esse código **já existe no 5.10
local** (`drivers/regulator/qcom_smd-regulator.c`), é o único lugar
da árvore ACK onde `pm8953` aparece. PON/RTC/GPIO/MPP/ADC usam
compatibles genéricos de família (`qcom,pm8916-pon`,
`qcom,pm8941-rtc`, `qcom,spmi-gpio`, `qcom,spmi-adc5` etc.), vários
já presentes no 5.10. Nada disso é charging.

## Árvore ACK local (5.10.276): inventário exato

Greps executados em `common-android13-5.10/`:

- `pmi632` (case-insensitive, .c/.h/.dtsi/.dts/.yaml/Kconfig): **0 arquivos**.
- `pm8953`: só `drivers/regulator/qcom_smd-regulator.c` +
  binding `qcom,smd-rpm-regulator.yaml` (reguladores RPM).
- `qpnp` em `drivers/power/`: **0 arquivos**.
- `drivers/power/supply/` Qualcomm: só `qcom_smbb.c`. Sem
  `qcom_smbx`, `qcom_qg`, `qcom_fg*`, `qpnp-smb5`, `smb135x`
  (o `smb347-charger.c` presente é Summit I2C).
- `drivers/spmi/`: `spmi.c` + `spmi-pmic-arb.c`
  (`qcom,spmi-pmic-arb`) — o árbitro SPMI existe.
- `drivers/mfd/qcom-spmi-pmic.c`: compatibles até PMI8998/PM8005;
  **sem** `qcom,pmi632`, sem `qcom,pm8953` (mas tem o genérico
  `qcom,spmi-pmic`, que é como o downstream descreve os dois).
- `drivers/regulator/qcom_spmi-regulator.c`: tabelas até
  PM660/PM660L/PMS405; sem PMI632 (o PMI632 nem tem reguladores
  principais — LCDB à parte) e sem PM8953 (que é RPM/SMD, acima).
  `qcom_usb_vbus-regulator.c`: só `qcom,pm8150b-vbus-reg`.
- `drivers/iio/adc/qcom-spmi-adc5.c`: presente
  (`qcom,spmi-adc5`/`adc7`/`adc-rev2`) — é o ADC do PMI632/PM6150.
  Falta o canal `ADC5_BAT_THERM_100K_PU` (adicionado só na série do
  qcom_qg, nov/2026).
- `drivers/nvmem/qcom-spmi-sdam.c`: presente (`qcom,spmi-sdam`) —
  é por onde o `qcom_qg` lê o estado persistido (SDAM via NVMEM).
- `drivers/pinctrl/qcom/pinctrl-spmi-gpio.c`: até PM6150/PM6150L;
  sem `qcom,pmi632-gpio` (backport trivial: contagem de GPIOs).
- `drivers/power/reset/qcom-pon.c`: `pm8916-pon`, `pms405-pon`,
  `pm8998-pon`. `drivers/rtc/rtc-pm8xxx.c`: até `pm8941-rtc`.
  `drivers/thermal/qcom/qcom-spmi-temp-alarm.c`: presente
  (`qcom,spmi-temp-alarm`). `drivers/extcon/extcon-qcom-spmi-misc.c`:
  só `qcom,pm8941-misc`.
- DTS: existem `pm6150.dtsi`, `pm660.dtsi`, `pmi8998.dtsi` etc., mas
  **sem nó de charger/fuel-gauge em nenhum deles** (o pm6150.dtsi do
  5.10 tem PON, pwrkey, temp-alarm, adc5, gpio — e só). Não há
  `pmi632.dtsi` nem `pm8953.dtsi`.
- `gki_defconfig`: `CONFIG_SPMI=y` e mais nada do assunto (sem
  MFD_SPMI_PMIC/charger/nvmem-qcom ligados). Os fragments
  `a01q-510*.fragment` ainda não têm nenhuma linha de charging.

APIs do 5.10 que o backport usaria, verificadas na árvore:
`power_supply_batinfo_ocv2cap`, `power_supply_am_i_supplied`,
`power_supply_get_battery_info` e `monitored-battery`/`simple-battery`
existem; `nvmem_cell_read_u32`, `devm_regmap_init_spmi`,
`linux/bitfield.h` existem, e até `linux/cleanup.h` existe (backport
do ACK, com `DEFINE_FREE`/`__free` — o `qcom_qg` usa `cleanup.h`,
então essa parte pode nem precisar de adaptação; conferir os helpers
exatos que ele usa contra os do ACK).
Drift esperado adicional: assinaturas de probe/remove (5.10 ainda
`int remove`), `power_supply_register` vs devm, helpers de
`property.h`/fwnode, IIO consumer, e o fato de as séries upstream
serem baseadas em power-supply for-next de 2026 (7.x) — backport é
reescrita de cola, não cherry-pick.

## Downstream 4.9 Samsung/Qualcomm: o que o A01 usa hoje

Config que boota (`config-v13-final`): `CONFIG_QPNP_SMB5=y`,
`CONFIG_QPNP_QG=y`, `CONFIG_SPMI_MSM_PMIC_ARB=y`,
`CONFIG_MFD_SPMI_PMIC=y`, `CONFIG_QPNP_REVID=y`,
`CONFIG_NVMEM_SPMI_SDAM=y`, `CONFIG_QPNP_TYPEC=y`,
`CONFIG_REGULATOR_QPNP=y` (+LABIBB/LCDB), `CONFIG_OF_BATTERYDATA=y`.
Atenção: a mesma config liga `QPNP_FG`, `QPNP_SMBCHARGER`,
`QPNP_VM_BMS`, `QPNP_LINEAR_CHARGER`, `SMB135X/1360/1355/1351` — isso
é defconfig genérico da família, **não** significa que esses chips/
blocos existam no A01. Evidência de hardware é o DTS: PMI632 com
`qcom,qpnp-smb5` + `qcom,qpnp-qg`.

Tamanho do stack downstream (`drivers/power/supply/qcom/`):
`qpnp-smb5.c` 4227 + `smb5-lib.c` 6291 + `qpnp-qg.c` 4377 +
`qg-*.c` ~1977 + `step-chg-jeita.c` 1360 + `pmic-voter.c` 695 +
`battery.c` 1734 ≈ **20,7 mil linhas**, fora headers, schgm-flash,
batterydata-lib e qpnp-revid. Nesse 4.9 o `qpnp-smb5` só conhece
PM855B e PMI632 (subtype `0x25` via revid; PM8953 é `0x16`).

Parâmetros elétricos do PMI632 no downstream (teto do silício, não
do A01): FCC até 3 A (passo 50 mA), FV 3,6–4,8 V (passo 10 mV),
ICL USB até 3 A, OTG 0,5–1 A, JEITA comp até 1,575 A, AICL
thresholds 4,0–4,7 V (5 V) / 4,0–8,8 V (contínuo), HVDCP máx 9 V
no PMI632, workarounds próprios (weak-adapter, USBIN-OV,
charge-termination, moisture-protection rev≥2), iterm com fator de
escala próprio (1525). **Nada disso é o limite do A01**: o aparelho
é 5 W (5 V/1 A) com bateria de 3000 mAh. Quem manda é o perfil
Samsung no DTBO stock + thermal-mitigation — extrair de lá, nunca
copiar teto de silício nem os 4,40 V/1,50 A/500 mA do teste
PM8150B da série SMB5.

O que o downstream faz que o mainline (mesmo com as séries novas)
**não** faz: step-charging, SW-JEITA completo, thermal-mitigation
por zonas (cooling-maps do charger em `sdm439-pmi632.dtsi`: 7 níveis
de 38–50 °C), BCL (brownout throttling por SOC/vbat), flash-disable
por SOC, moisture detection, Qnovo (não neste aparelho), voters de
FCC/ICL/FV com múltiplos clientes (thermal, USB, userspace Samsung),
e a integração com health HAL/`battery` psy que o Android espera.

## O que um backport pro 5.10 envolveria

### Rota recomendada: upstream enxuto (smbx+SMB5+PMI632, qcom_qg)

1. **Cola SPMI primeiro** (pré-requisito de tudo, degrau 1 do plano):
   nó do árbitro SPMI do SDM439 no DTS novo, `qcom,spmi-pmic` (ou
   compatibles novos `qcom,pm8953`/`qcom,pmi632` no mfd, como o
   mainline fez em 2023), IRQ mapping do PMIC arb. Sem isso nenhum
   bloco do PMI632/PM8953 faz probe — foi o estado do cheip-os.
2. **`pmi632.dtsi` novo** a partir do mainline 2023+ (temp-alarm,
   adc5@3100, adc-tm@3500, sdam, gpio@c000, LPG, vbus@1100,
   typec@1500) somando os nós que o mainline não tem: charger
   (chgr/dcdc/batif/usb/misc como um nó só, no estilo do binding
   `qcom,pmi8998-charger`) e fuel-gauge@4800 + nvmem-cells do SDAM
   @b100. Endereços/IRQs minerados do downstream/DTBO stock.
3. **`qcom_smbx` SMB2 (6.5) + série SMB5 (2025/2026) backportados**,
   com adaptação de API pro 5.10, e **extensão nova pro PMI632**:
   compatible `qcom,pmi632-charger`, parâmetros elétricos próprios
   (não os do PM8150B), diferenças downstream conhecidas: sem PD,
   VCONN hardware, conector micro-USB/registro de tipo, HVDCP ≤9 V
   (e no A01, provavelmente HVDCP desligado — carga é 5 V),
   workarounds weak-adapter/USBIN-OV/termination, escala de iterm.
   APSD/BC1.2 + AICL são o coração pro A01 (DCP 5 V/1 A vs SDP
   500 mA). Quick Charge: fora (nem o SMB2 mainline suporta).
4. **`qcom_qg` backportado** (807 linhas, o menor dos dois):
   conferir `cleanup.h` do ACK, adaptar probe/remove, canal
   `ADC5_BAT_THERM_100K_PU` no adc5, nó `fuel-gauge@4800` com
   `io-channels` batt-therm, `power-supplies` apontando pro charger
   (não pro typec, no A01), e `monitored-battery` simple-battery
   com OCV/capacidade/limites do perfil Samsung stock.
5. **VBUS/OTG**: backport do compatible PMI632 no
   `qcom_usb_vbus-regulator`, cuidando da fronteira de registros com
   o charger no mesmo periférico DCDC@1100 (a série SMB5 documenta
   essa divisão pro PM8150B; confirmar pro PMI632 no downstream).
   Sem isso, OTG morre e o `usb_otg` fica sem `vbus_otg-supply`.
6. **Thermal mínimo**: temp-alarm + adc-tm já existem no 5.10;
   ligar pelo menos um teto térmico simples (reduzir FCC/ICL ou
   parar carga acima de X °C) — o mainline smbx não tem
   thermal-mitigation downstream, então isso é código nosso ou
   userspace. Não subir sem nada.
7. **Config**: `CONFIG_SPMI`, `MFD_SPMI_PMIC`, `CHARGER_QCOM_SMB2`
   (nome herdado), `BATTERY_QCOM_QG`, `NVMEM_QCOM_SPMI_SDAM`,
   `QCOM_SPMI_ADC5`, `REGULATOR_QCOM_USB_VBUS`, tudo `=y`
   (monolítico, conforme o plano).

Estimativa honesta dessa rota: o código é pequeno (~2–3 mil linhas
backportadas/estendidas), o custo é **validação elétrica** — cada
limite errado é risco real pra bateria. Não é degrau de uma tarde;
é o degrau 4 do plano com bancada de teste (fonte, multímetro/
medidor USB, log de V/I/T durante carga completa).

### Rota descartada: transplantar downstream 4.9

~20,7 mil linhas + pmic-voter + batterydata + revid + extcon
downstream + bindings `qcom,*` mortos, tudo contra APIs de 4.9
(power_supply, IIO/vadc downstream, thermal cooling-device,
wakelocks). Traz JEITA/step/thermal de graça, mas é um fork
inmantível dentro do 5.10 e colide com o DTS novo mainline-style.
Só faria sentido se o objetivo fosse Android gráfico completo com
health HAL Samsung — que o plano já classifica como outro projeto.

### Rota mínima de bring-up (antes do charging de verdade)

Read-only primeiro: só `qcom_qg` (medir V/I/SOC/T sem tocar no
charger) + log. Isso já destrava saber se a bateria está morrendo
durante os testes de boot, sem risco elétrico novo. Charger entra
depois, com limites conservadores (ICL/FCC ≤ stock, FV = stock) e
teste vigiado.

## Risco de rodar sem charging confiável

Sem driver, o PMI632 fica com o estado que o bootloader deixou
(ABL tem app de carga/off-mode charging e programa o SMB5 antes do
kernel). Isso **não** é "carrega sozinho e tá tudo bem":

- **Watchdog do charger**: o SMB5 tem wdog (periférico misc,
  IRQ `wdog-snarl`) que o downstream peta; sem pet, o comportamento
  esperado é o charger sair do estado configurado (parar de carregar
  ou voltar a defaults) depois do timeout. Sintoma clássico de
  mainline sem charger: plugado, não carrega, ou carrega um pouco e
  para.
- **ICL default**: sem APSD/AICL do kernel, a corrente de entrada
  pode ficar no default seguro (100/500 mA) — com a tela/WiFi
  ligados o aparelho pode **descarregar plugado** e morrer no meio
  de um teste, parecendo brick/bootloop.
- **Sem gauge**: Android/health HAL sem `battery` psy = sem nível,
  sem health, shutdown por bateria baixa imprevisível ou ausente,
  e o bring-up fica cego (não dá pra distinguir "kernel travou" de
  "bateria acabou"). BCL ausente = sem throttling por vbat/SOC
  baixo → brownout sob carga (CPU+WiFi+display) com SOC baixo,
  reset sujo e risco de corrupção de filesystem.
- **Sem JEITA/thermal**: se o estado herdado do bootloader carregar
  de verdade, carrega sem a curva térmica Samsung (step/JEITA/
  mitigation 38–50 °C). As proteções de hardware do PMI632
  (OV/OC/terminação) continuam existindo, mas a margem térmica do
  projeto Samsung some. Bateria de 2020, já velha: não é o lugar de
  economizar.
- **OTG/VBUS e detecção**: sem charger/extcon, OTG não sobe VBUS e
  a detecção de cabo pro USB gadget/adb pode ficar inconsistente —
  justamente a ferramenta de bring-up do degrau 2.
- **Descarga profunda**: testes longos sem carga confiável levam a
  bateria a corte do PMIC; recuperar de descarga profunda em
  aparelho sem bateria removível é lento e às vezes exige o
  off-mode charging stock (que continua existindo via bootloader —
  é a rede de segurança: desligado, plugado, ele carrega pelo ABL).

Regra prática que sai daqui: **bring-up só com bateria >50%** (já é
regra do projeto pra flash), sessões curtas, recarregar desligado
pelo caminho stock entre testes, e nada de deixar o 5.10 "carregando
sozinho" sem supervisão até o degrau de charging estar validado com
log V/I/T. O risco maior não é explosão — é morte silenciosa de
bateria, brownout confundido com bug de kernel, e um limite errado
(FV/FCC de outro PMIC) cozinhando uma bateria velha devagar.

## Ordem sugerida dentro do degrau 4

1. Extrair do DTBO stock: perfil de bateria Samsung (OCV, capacidade,
   FV, FCC, ICL, JEITA, thermal-mitigation) — fonte única de limites.
2. Cola SPMI + `pmi632.dtsi`/`pm8953.dtsi` (degrau 1) com adc5,
   temp-alarm, sdam, gpio, PON/RTC provados por log.
3. `qcom_qg` read-only: SOC/V/I/T batendo com o downstream 4.9 no
   mesmo aparelho (comparar lado a lado antes de confiar).
4. `qcom_smbx`+SMB5+PMI632 com limites conservadores stock,
   APSD/AICL, watchdog petado, teste de carga vigiado com medidor
   USB e log térmico; só depois OTG/VBUS.
5. Teto térmico mínimo + comportamento em suspend/resume e
   plug/unplug repetido. Health HAL/Android por último.

## Fontes

Locais: `common-android13-5.10/` (greps citados),
`~/workspace/a01-kernel-v13-clean-ksu-modern/kernel-src/` +
`config-v13-final`, `PLANO-510.md`.

Web (URLs verbatim dos resultados de busca):

- SMB2 mainline (2023): https://lwn.net/Articles/921641/
- SMB5 v4 (ago/2026, PM7250B/PM8150B):
  https://lore.kernel.org/lkml/80f088f1-a11d-4129-bf26-f8224c94b534@ixit.cz/T/
- SMB5 série original (jun/2025): https://lkml.indiana.edu/2506.2/06623.html
- qcom_qg (nov/2026, PMI632/PM6150):
  https://lore.kernel.org/linux-devicetree/avatRCrAgoPjV7rP@monoceros/T/
- qcom_qg testado em Mi A3/PMI632:
  https://lore.kernel.org/linux-arm-msm/20261115012247.621144-1-majidhhdri@gmail.com/
- PMI632 mainline 2023 (FP3):
  https://lore.kernel.org/linux-doc/20230525114827.GM423913@google.com/T/
- PMI632 typec/VBUS (jan/2024): https://lwn.net/Articles/958331/
- FG Gen3 série (dez/2026, PMI8998/PM660):
  https://lore.kernel.org/lkml/20261209-relaxed-resourceful-numbat-5fe5da@quoll/T/
- SMB1351 série (2026, I2C paralelo):
  https://lore.kernel.org/lkml/20261013-big-honeybee-from-jupiter-4cac08@quoll/T/
- A01 experimental sem power-supply:
  https://github.com/cheipstudio-cmyk/cheip-os/issues/264
- A01 3000 mAh/5 W/micro-USB (SM-A015M): https://en.wikipedia.org/wiki/Samsung_Galaxy_A01
