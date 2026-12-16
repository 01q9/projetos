# Degrau 1 — cola do SDM439 compilando na ACK 5.10 (2026-12-16)

Autorizado pela Lizi em 2026-12-15 21:21 -03 ("degrau 1 de verdade",
30 capetas + 1 coordenador). Nada flashado, aparelho intocado.
Flash futuro só com backup TWRP novo fora do SD formatado, bateria
>50% e ordem explícita dela. Rollback: TWRP restore só boot v13/v14.

## O que entrou (patch `0001-degrau1-cola-sdm439.patch`, 21 arquivos)

Base ACK `android13-5.10-lts` @ `3a8c2a13132345bd4635d207f13e53524d4f1cb1`
(5.10.276), clang/LLD 14.0.6, `LLVM=1 -j4`, sem LTO/CFI/debug.

- **GCC** `gcc-msm8917.c` (msm89x7-mainline 7.1.3) com `qcom,gcc-sdm439`
  + header `qcom,gcc-msm8917.h` (único header GCC do DTS; 8909/8953 são
  mutuamente exclusivos e ficaram fora). Adaptações 5.10:
  `qcom_cc_really_probe(pdev, ...)` e `#include <linux/of_device.h>`
  (erro real de build: implicit declaration de
  `of_device_get_match_data`, corrigido).
- **RPMCC** (`clk-smd-rpm.c`): tabelas 8917/8937/8940/SDM429.
  SDM439 usa `qcom,rpmcc-sdm429` (não existe rpmcc-sdm439).
- **RPMPD/regulators**: `qcom,sdm439-rpmpd` com desc própria
  (VDDMD=SMPA1), compatibles genéricos `qcom,rpm-msm8937`/`qcom,smd-rpm`
  no smd-rpm; tabela PM8953 SMD já existia na ACK. Sem consumidores
  votando tensão neste degrau.
- **Pinctrl** `pinctrl-msm8917.c` (134 GPIOs,
  `qcom,msm8937-pinctrl`/`qcom,sdm439-pinctrl`, intr_target_reg explícito).
- **Watchdog** `qcom-wdt.c`: takeover no probe se o ABL deixou armado
  (reprograma BARK/BITE pro timeout do DT = 30 s, `WDOG_HW_RUNNING`,
  teto KPSS de 20 bits). DTS `qcom,kpss-wdt@b017000`, sleep_clk 32768,
  sem IRQ. `CONFIG_WATCHDOG_HANDLE_BOOT_ENABLED=y`, OPEN_TIMEOUT=0.
- **TSENS**: compatible MSM8937/SDM439 no driver (nó DTS ainda fora).
- **DTS novo**: `msm8937.dtsi` + `sdm439.dtsi` + `samsung-a01q.dts`
  (model/compatible `samsung,a01q`, `qcom,msm-id=<353 0>`,
  reserved-memory literal do stock). `qcom,board-id` omitido: DTBO
  stock (SM-A015F) tem 9 overlays `<0xb 0xf1..0xf9>` e o da placa
  SM-A015M não foi confirmado — não inventado.
  Periféricos (eMMC/SD/UART/USB/SPMI filhos) nascem `disabled`;
  quem está okay é a cola + watchdog.
- **Config**: `a01q-510-degrau1.fragment` (degrau 0 + cola built-in).
  Pegadinha registrada: merge_config sem `ARCH=arm64` no ambiente
  derruba `ARCH_QCOM` e a cola inteira em silêncio — merge certo é
  com `ARCH=arm64 LLVM=1` exportados.

## Resultado verificado (compilou)

- Objetos da cola + DTB: EXIT=0. Build completo interrompido uma vez
  por restart da VM perto do fim, retomado incremental: **EXIT=0**,
  zero `error:`/`warning:` no log final.
- Image: `Image-5.10.276-a01q-degrau1`, 27.556.352 B, sha256
  `c353b3fe36edb7669eac94db80f8446a02b54be528b1ed4256d8bf2f1157efbb`
- DTB novo: `samsung-a01q-degrau1.dtb`, 7.632 B, sha256
  `87c01e575e7c38027e0ee336c1b79b116dc7b85daba3cc269d46acc79d104a0f`
- boot.img: `boot-a01q-v15-510-gki-degrau1.img`, 67.108.864 B (64 MiB),
  sha256 `87dce16b71a913c590901d64ff4d10dde4ce5371a79c12ab6fb93f65aae92f91`
  (repack header v2, ramdisk/cmdline do v14, DTB NOVO, AVB recalculado,
  Image gzipada p/ 11.791.160 B). Artefato local; release com asset
  continua bloqueada (uploads.github.com fora dos hosts registrados).

## NÃO verificado / esperado

- **Não testado no aparelho e esperado ainda NÃO bootar até init**:
  eMMC/UART/USB desabilitados no DTS, regulators sem filhos/consumidores,
  sem ramoops preparado, board-id desconhecido (DTBO stock pode nem
  aplicar), memória fixada em 2 GiB no DTS (confirmar variante).
- Compilar prova a cola fecha em C/DT; não prova probe, clock, tensão
  nem watchdog petando de verdade. Isso só o aparelho diz.

## Degrau 2 proposto

1. Backup TWRP novo fora do SD formatado (pré-requisito de qualquer flash).
2. Ramoops/pstore preparado + kernel leitor testado sozinho (cegueira
   de bring-up é o gargalo; UART gpio4/5 é interno, sem log exposto).
3. Ligar eMMC (nós/supplies/pinctrl já staged da frente emmc-sdhci,
   sem `supports-cqe` no primeiro boot) + regulators PM8953 com filhos.
4. USB ChipIdea/PHY pra adb gadget; SPMI/PMIC filhos; charging PMI632
   (perfil DTBO 3000 mAh, primeiro teste ≤1 A supervisionado).
5. Só depois: display MDP5/painel, freedreno A505, wcn36xx, ION,
   KernelSU v3.4.2 built-in (manager troca junto).
