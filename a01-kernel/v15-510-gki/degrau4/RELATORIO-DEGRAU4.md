# Degrau 4 — charging PMI632 + WiFi wcn36xx/pronto-v3 (2026-12-16)

Ordem da Lizi: "degrau 3 e logo em seguida o 4", depois
"só pare no ultimo degrau" (7:41 PM -03). Degrau 3 já estava
fechado. **Nada foi flashado, o aparelho não foi tocado**
(sem SSH pro A01). Flash continua exigindo backup TWRP novo
fora do SD formatado, bateria >50%, carregador e ordem
explícita dela pro flash em si.

## O que compilou

Build incremental sobre `out-degrau3` (cópia), clang/LLD
14.0.6, `ARCH=arm64 LLVM=1`, `-j2`:

- merge_config gki_defconfig + `a01q-510-degrau4.fragment`: EXIT=0
- olddefconfig: EXIT=0; símbolos do degrau 4 sobrevivem =y
  (`CHARGER_QCOM_PMI632_SMB5`, `BATTERY_QCOM_PMI632_QG`,
  `REGULATOR_QCOM_USB_VBUS`, `WCN36XX`, `QCOM_WCNSS_PIL`)
- `make Image qcom/samsung-a01q.dtb`: **EXIT=0** na segunda
  tentativa, 0 warnings no log final.
  - 1ª tentativa EXIT=2: `qcom_pmi632_qg.c:428` passava
    `&qg->info` pra `power_supply_get_battery_info()` que
    espera `struct power_supply_battery_info *` (API 5.10).
    Corrigido alocando `qg->info` com devm_kzalloc antes.
    Registrado na issue #9.

| artefato | tamanho | sha256 |
|---|---|---|
| Image-5.10.276-a01q-degrau4 | 30.202.368 B | `4355e92a8d71662b8239bf76a42864afbabd1f9663ced658f993300fdbdcb266` |
| samsung-a01q-degrau4.dtb | 24.959 B | `6f19bab27c8bf114584ff548463d6f8591ffe479786b102fd59b00551fad850a` |
| boot-a01q-v15-510-gki-degrau4.img (header v2, 64 MiB, doador v14-oc, self-verify ok) | 67.108.864 B | `70945d8a42b6295d03135c0dacbfa4863996fa5aacf6563667185b66f776fcb2` |
| a01q-510-degrau4.fragment | — | `d9a04d3cdc8ee49bbc31611abe19a9d5eef7f8bd115201061aa3cac28d05d377` |
| 0004-degrau4-charging-pmi632-wifi.patch (16 arquivos, +2512/-51 sobre a baseline pré-degrau4 `ff8e20d2…`) | 2.772 linhas | `a6ab7d2fefd3b03441196bc82446f1776ce5e25022d31ffa9a5bb7f9795a125b` |

Binários ficam na VM (upload de release bloqueado).
Fonte/docs sobem pro GitHub `01q9/projetos` em
`a01-kernel/v15-510-gki/degrau4/` (+ fragmento na raiz do
projeto, como nos degraus anteriores).

## O que entrou

### Charging PMI632 (SMB5 + QGauge)
- `drivers/power/supply/qcom_pmi632_charger.c` (novo, ~1194
  linhas): platform child do MFD SPMI, regmap do pai,
  compatible `qcom,pmi632-charger`, base do `reg` DT.
  **Tetos duros no driver: FCC ≤1,0 A, ICL ≤1,0 A,
  FV ≤4,40 V (clamp, não alvo).** APSD/BC1.2 (micro-USB,
  sem PD/HVDCP/QC — caminhos QC desligados), watchdog pet,
  IRQ de plug, power supplies `usb` + `battery`.
- `drivers/power/supply/qcom_pmi632_qg.c` (novo, ~478
  linhas, somente leitura): compatible `qcom,pmi632-qg`,
  psy renomeado pra **`bms`** (o `battery` é do charger,
  como no downstream), base via propriedade `reg`.
  Escalas downstream confirmadas; SDAM só leitura;
  sem tabela OCV verificada, capacity degrada pra
  SDAM rotulado ou `-ENODATA` — nunca % inventado.
- MFD: compatibles `qcom,pm8953`/`qcom,pmi632` em
  `qcom-spmi-pmic.c` (match/log; pai já probava via fallback).
- VBUS: compatible `qcom,pmi632-vbus-reg` no driver, mas
  **nó `vbus@1100` disabled** — OTG fora deste degrau
  (ilim não programado/testado).
- ADC5: canais PMI632 `bat_therm` 100k PU (`0x4a`) e
  `bat_id` 100k PU (`0x4b`) na tabela — sem isso o probe
  do adc5 rejeitaria o canal declarado no DTS.
- DTS: novo `pmi632.dtsi` (SID 2/3 extraídos do
  `msm8937.dtsi`, labels preservados) com
  `charger@1000`, `fuel-gauge@4800`, `vbus@1100` disabled,
  `sdam@b100` disabled; bateria da placa em
  `samsung-a01q.dts` como `simple-battery`
  **pré-identidade: 500 mA / 4,20 V**, 3000 mAh,
  charge-term 100 mA do stock, **sem tabela OCV**.
  Default de FV sem perfil no driver também baixado
  pra 4,20 V; 4,40 V só como teto duro pós-identidade.
- Bindings YAML novos pra charger/QG (parseiam; check
  formal não rodou — dtschema ausente na VM, maintainer
  placeholder, não inventado).

### WiFi wcn36xx / pronto-v3
- `drivers/remoteproc/qcom_wcnss.c`: suporte
  `qcom,pronto-v3-pil` (SDM439) — power-domains RPM
  cx/mx via `dev_pm_domain_attach_by_name` +
  `pm_runtime_get_sync/put_sync` em start/stop, único
  regulator `vddpx` 1,8 V. Offsets pmu/spare na forma
  pronto-v2 (não verificado em aparelho).
- DTS da placa: nó wcnss `status = "okay"`, iris
  `qcom,wcn3620`, SMP2P/SMSM, pinctrl gpio76–80,
  memória reservada `wcnss_fw_mem` já existente.
  Firmware (`wcnss.mdt` + segmentos, NV) vem do vendor
  no aparelho — **nada de firmware/NV sobe pro GitHub**
  (NV pode ter MAC/calibração).
- Config: `WCN36XX`, `QCOM_WCNSS_PIL/CTRL`, SMD/SMP2P/
  SMSM, `QCOM_SYSMON+QRTR+QRTR_SMD` juntos (SYSMON sem
  QRTR mataria o probe do wcnss), tudo =y.

## Verificado

- Image + DTB compilam EXIT=0, 0 warnings; boot.img
  header v2 repackado do doador v14-oc com self-verify.
- Tetos elétricos no código: FCC/ICL ≤1,0 A, FV clamp
  4,40 V, setpoint pré-identidade 500 mA/4,20 V.
- Patch incremental gerado contra baseline pré-degrau4
  (não mistura degraus 1–3).
- 23 helpers (20 charging + 3 WiFi) trabalharam só em
  `degrau4/staging/`; integração feita pelo coordenador.

## NÃO verificado (compilar ≠ funcionar)

- **Nada testado em aparelho.** Charging real, APSD
  classificando DCP/CDP/SDP, corrente real no medidor
  USB, temperatura da bateria, SOC do QG, sinal de
  corrente (convenção downstream sugere negativo
  carregando — TODO no driver), watchdog bark/pet em
  runtime, suspend/resume com plug.
- Perfil de bateria da unidade dela: DTBO local é
  SM-A015F (não o SM-A015M dela); perfis 3000 mAh
  FV 4,40 V/FCC 1,8 A de lá **não** foram copiados.
  Identidade no kernel 4.9 pendente (roteiro pronto em
  `staging/13-identidade/ROTEIRO-IDENTIDADE-4.9.md`).
- JEITA/step-charging/thermal-mitigation downstream
  não portados por completo; limites térmicos
  (parar ≥45 °C etc.) são proposta, não medição.
  Temperatura via ADC5 100k PU vs 30k PU do downstream:
  comparar lado a lado no aparelho.
- WiFi: iris wcn3620 é inferência forte, não certeza
  (wcn3680 residual); caminho exato do firmware no
  vendor dela não confirmado; scan/DHCP não testados;
  `SDM439_VDDMX` vs variante always-on do stock
  não verificado.
- Binding check formal não rodou (dtschema ausente).

## Próximos passos que dependem da Lizi

1. Backup TWRP novo fora do SD formatado (rescue plan v2)
   — sem ele, nenhum flash.
2. Identidade da unidade no 4.9 (roteiro pronto, só
   leitura) — destrava perfil de bateria/painel/touch.
3. Canário pstore + roteiro de 1º boot supervisionado
   (degrau 3) com delta do degrau 4: boot desplugado,
   plug só via medidor USB depois de sinal de vida,
   sessão plugada curta, abortar desplugando primeiro.
4. Confirmar medidor USB disponível pra sessão de carga.

Seguindo a ordem "só pare no ultimo degrau", o próximo é
o degrau 3.5 (DSI PHY/PLL 12nm + painel + LCDB/PWM LPG),
sem parar pra pedir ordem. Portões de flash inalterados.
