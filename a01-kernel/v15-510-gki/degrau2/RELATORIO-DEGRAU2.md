# Degrau 2 — boot mínimo enxergável compilando (2026-12-16)

Autorizado pela Lizi em 2026-12-15 23:05 -03 ("degrau 2, só paro
quando tiver finalizado", 30 capetas + coordenador). Nada flashado,
aparelho intocado, sem SSH. Flash só com backup TWRP novo fora do
SD formatado, bateria >50% e ordem explícita dela. Rollback v13/v14.

## O que entrou (patch incremental `0002-degrau2-boot-minimo.patch`, 4 arquivos)

Sobre o degrau 1 (patch 0001 intacto). Base ACK android13-5.10-lts
5.10.276, clang/LLD 14.0.6, -j4, sem LTO/CFI/debug, tudo built-in.
Fragmento novo: `a01q-510-degrau2.fragment` (degrau 1 + parte 3).

- **Ramoops/pstore**: layout LITERAL do DTBO stock
  `ramoops@9fb00000` 1 MiB, record/console/ftrace/pmsg 256 KiB,
  sem ecc — o kernel v14 (4.9, PSTORE_RAM=y confirmado) é o leitor
  pós-crash de graça. Reservados também sec_debug 9MiB e ss_plog
  2MiB vizinhos. `PANIC_TIMEOUT=0` (o -1 herdado reiniciava na
  hora e sobrescrevia os records — correção da frente 02),
  `LOG_BUF_SHIFT=19`. Sem max-reason (record único; decisão
  coordenador entre frentes 01/03). Record deflate cru do 5.10
  não casa com zlib do leitor 4.9: sai `.enc.z` decodificável
  offline na VM (roteiro em staging/03-pstore-leitor.md).
- **eMMC**: sdhc_1 ligado na placa, supplies l8 2,9V/l5 1,8V,
  pinctrl sdc1, caps hs200/hs400-1_8v, regs hc/core/cqhci/ice,
  clock ice. **Sem supports-cqe no 1º boot.** Nome do nó mantido
  `sdhci@7824900` (contrato bootdevice da cmdline). SD sdhc_2
  também ligado (l11/l12, cd gpio67 ACTIVE_HIGH — polaridade
  NÃO provada, TODO teste com/sem cartão).
- **Regulators PM8953 filhos mínimos** (só com consumidor, pra
  late-cleanup não desligar rail vivo): s3/s4/l5(always-on)/l7/
  l8/l11/l12/l13/l23 + vph_pwr fixed. Tensões stock/DTBO/boards,
  nenhuma inventada.
- **SPMI/PMIC filhos**: pon GEN1 (pwrkey KEY_POWER, resin
  KEY_VOLUMEDOWN), vadc, adc5 PMI632, temp-alarm x2, rtc
  pm8941, mpp, gpio PM8953/PMI632 (patch pinctrl-spmi-gpio
  +2 compatibles 8 pinos), sdam. Charger/QG/vbus FORA (degrau 4,
  1º teste ≤1A supervisionado).
- **USB**: correção de modelo — PHY é femto 28nm
  `qcom,usb-hs-28nm-femtophy@6c000`, não ULPI 8916 do degrau 1.
  Nó usb reg split core/vendor, reset core, assigned 133333333,
  dr_mode peripheral, supplies l23/l7/l13. Config:
  USB_CHIPIDEA_UDC/HOST=y (bool sem default, faltavam — sem UDC
  não havia gadget), PHY_QCOM_USB_HS_28NM=y, ULPI desligado.
  Sem extcon dummy (driver não existe na ACK). Adb só nasce no
  second-stage init+vendor: evidência tardia, ramoops é a cedo.
- **UART** blsp1_uart2 ligado (console interno gpio4/5; sem
  earlycon/console=ttyMSM0 — polling sem clock pode travar
  antes do ramoops; console=null mantido).
- **TSENS** qfprom+thermal-sensor 11 sensores, 11 thermal-zones
  só trip hot 85°C, sem critical (poweroff provado primeiro) e
  sem cooling. Offset calibração NÃO verificado no SDM439.
- **Reboot**: POWER_RESET_MSM=y (pshold do degrau 1 estava morto),
  PON mode-bootloader/recovery. sec_reboot/download fora.
- **Board/memória**: board-id continua omitido (base stock não
  tem; vive nos 9 overlays DTBO SM-A015F <0xb 0xf1..0xf9>,
  SM-A015M não confirmado — não inventado); qcom,pmic-id stock
  restaurado; memory renomeado `memory` (patch do ABL) 2GiB.
- **Fora de propósito**: cpufreq (SMP por PSCI, freq do ABL),
  IOMMU (eMMC/USB sem iommus no stock), charging, display,
  wcn36xx, KernelSU (degrau 6). Cmdline byte-idêntica ao v14.

## Resultado verificado (compilou)

- DTB: EXIT=0. Image: **EXIT=0**, zero error/warning no log.
- Image `Image-5.10.276-a01q-degrau2` 29.067.776 B sha256
  `584c09341526dea046a7385becef4e7ee9c22cfacc8ccb6da67e5506aa228bd8`
- DTB `samsung-a01q-degrau2.dtb` 16.933 B sha256
  `29a222afd950be714dae86834fa4708c540a2a493178806db5425f81722cd2bd`
- boot.img `boot-a01q-v15-510-gki-degrau2.img` 67.108.864 B
  sha256 `c959b672b37851bdb787d9a0b953dd81ada963274d8ed5873528a1fdfa452efc`
  (header v2, ramdisk/cmdline v14, DTB novo, AVB recalculado,
  Image gzipada 11.817.566 B). Artefato local; release com asset
  segue bloqueada (uploads.github.com fora dos hosts).

## Erros reais no caminho

- Nenhum erro de compilação. Achados corrigidos antes de compilar:
  USB_CHIPIDEA_UDC/HOST desligados no degrau 1; PHY ULPI errada;
  PANIC_TIMEOUT=-1; pshold sem driver; reg-names sdhci
  hc_mem/core_mem; fragmento degrau2 herdava PHY_QCOM_USB_HS=y
  contraditório (limpo). Registrados na issue #9.

## NÃO verificado / esperado

- **Não testado no aparelho.** Compilar não prova probe de
  eMMC/USB/SPMI, clock, tensão, watchdog petando, ramoops
  persistindo pós-bite, nem ABL aplicando DTBO stock sobre DTB
  novo (destino da partição dtbo/vbmeta é decisão pré-flash).
- Riscos nomeados: polaridade CD SD, calibração TSENS, board-id
  F↔M, painel/touch/batt-id da unidade (degrau 3/4), TWRP como
  leitor pstore não validado (canário pré-flash em staging/03).

## Degrau 3 proposto

1. Backup TWRP novo fora do SD formatado + canário pstore no v14
   (sem flash) + identidade da unidade (painel/touch/batt-id/
   board-id lidos no 4.9, sem flash).
2. Decidir dtbo/vbmeta e só então 1º boot supervisionado do
   degrau 2 lendo ramoops (roteiro staging/03).
3. Display MDP5/DSI/painel fbcon/KMS software (driver de painel
   com init do DTBO, PWM LPG backport, LCDB fixo), freedreno depois.
