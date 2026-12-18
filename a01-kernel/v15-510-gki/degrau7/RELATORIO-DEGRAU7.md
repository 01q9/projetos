# Degrau 7 — endurecimento pré-boot (2026-12-18)

Ordem da Lizi: degrau 7, só testa quando finalizado; depois
autorizou editar/compilar a árvore e caçar bugs a noite toda.
**Nada flashado, aparelho intocado, sem SSH. Compilar ≠ bootar:
o 5.10 nunca bootou.**

## Correções aplicadas
- DTS: fechado `pmic@3` em pmi632.dtsi (não compilava); DTB novo
  decompilado confirma mdss/dsi/phy/lcdb/backlight/pwms/vbus/panel
  disabled, painel placeholder não identificado, dr_mode peripheral,
  eMMC HS200 (sem HS400, sem CQE).
- Charging/QG: probe desliga charging primeiro e em erro; bite/
  suspend/shutdown desligam; gate presença/OV/térmico por flags HW
  sem limiar inventado; UAF work, APSD stale, cache após escrita,
  base reg validada, races dpdm/QG. Revisão extra achou B1 (DT podia
  subir tetos pré-identidade) e B2 (teardown desarmava bite mesmo
  com disable falho) — corrigidos: DT só abaixa teto; bite fica
  armado se disable falhar. Tetos: 500 mA/4,20 V pré-identidade,
  duros 1,0 A/4,40 V.
- ION: secure/CP/QSECOM e ION_FLAG_SECURE fail-closed -EOPNOTSUPP,
  PREFETCH/DRAIN idem; fd leak MAP/SHARE e ALLOC v2, compat 32-bit
  ABI v2, máscara/align fail-open, user_refs teto, dedup race.
  CONFIG_DMABUF_HEAPS_CMA desligado (expunha CMA secure mapeável).
- Watchdog: log EN herdado + takeover incondicional (timeout DTS
  30 s existente); ramoops intocado; doc corrigida (panic morde
  15–30 s → fastboot estacionado).
- WiFi/cola: voto RPMPD CX NOM/MX TURBO provado no DTB stock,
  no_auto_boot (start manual supervisionado), leaks/double-disable,
  rails l6/l10/l17 always-on pro splash, eMMC sem HS400.
- DSI/LCDB/PWM: latentes de remove/estado corrigidos, PLL reg
  0x400 (evidência stock/downstream), endpoint recíproco. Tudo
  continua disabled, simple-framebuffer segue.
- KernelSU-Next v3.4.2 built-in, SUSFS fora; estado pré-flash no
  pacote (permissive documentado, neutralizar ksud/módulos/
  allowlist do 4.9, manager v3.4.2; rollback 4.9 = manager v3.2.0).

## Build limpo do zero
clang/LLD 14.0.6 pinado, merge+olddefconfig EXIT=0, zero =m,
build Image+DTB **EXIT=0 literal, 0 warnings** (log
build-image-degrau7.log; incremental pós-B1/B2 também EXIT=0,
strings B1/B2 conferidas na Image).

| artefato | tamanho | sha256 |
|---|---|---|
| Image-5.10.276-a01q-degrau7 | 31.074.816 B | f8ec869c6fab6a71411791ba6e56e5cf7d26484cd053bdc443651e0fa654e44b |
| samsung-a01q-degrau7.dtb | 25.829 B | 1f5e94af2ca3b4613a2f74af9f04ed10ec2eeff6d8b916c8ea696aab9feb9af7 |
| boot-a01q-v15-510-gki-degrau7.img | 67.108.864 B | ca9b5141f3c93b9bfa2eb4a1fb7d815db75d8ca8e49df1cfe6dfcd912be7ecba |
| .config (out-degrau7) | — | ac282ae6e24f2392c26c35c72e813d3499ecb58fb4a6f44afc992ff8a087e63a |
| a01q-510-degrau7.fragment | — | b9b90acec2e7a5badf7acea1517e3582dbcecebad82472483423b560fa76ab64 |

Boot.img header v2, page 2048, name msm8937, kernel gzip que
descomprime byte a byte pra Image, DTB embutido byte a byte igual
ao arquivo, footer AVBf — verificado por script. Baseline fix1
preservado (sha256 4/4 OK). Binários só na VM.

## Não verificado
Boot, charging/APSD real, WiFi, KMS/painel, KSU/manager, ramoops
real, simplefb no ABL. Falta dela no aparelho, nesta ordem:
backup TWRP novo fora do SD formatado, identidade no 4.9, canário
pstore, bateria >50% + carregador + medidor USB, ordem explícita
pro flash. Pacote: PACOTE-1-BOOT-SUPERVISIONADO.md.
