# Degrau 3 — display (MDP5/DSI/painel): relatório

Ordem da Lizi 2026-12-15 23:51 -03, 30 helpers + 1 coordenador.
Base ACK android13-5.10-lts @3a8c2a13 (5.10.276), monolithic,
tudo built-in, clang/LLD 14.0.6, -j4. **Nada flashado, aparelho
intocado, sem SSH.** Compilar não prova display acendendo.

## O que entrou
- DTS (patch 0003, só msm8937.dtsi + samsung-a01q.dts):
  regulators PM8953 L6 1.8V / L10 2.948–3.3V / L17 2.8–2.9V +
  pai vdd_l9_l10_l17_l18_l22=vph_pwr; pinctrl painel reset
  gpio60, TE gpio24 (mdp_vsync), touch 64/65, i2c3 gpio10/11;
  GCC pais dsi0pll=<&phy 1> / dsi0pllbyte=<&phy 0> (inversão
  byte=0/pixel=1); nós mdss@1a00000 + mdp@1a01000 (MDP5) +
  dsi@1a94000 (qcom,mdss-dsi-ctrl, IRQ child <4>, 3 lanes,
  assigned-clocks BYTE0/PCLK0) + phy@1a94400
  (qcom,dsi-phy-12nm) + apps_iommu@1e20000 (ctx MDP ASID 0x15,
  secure-id 17) + i2c_3@78b7000 — todos `disabled` (ver abaixo);
  pwms@bc00 (LPG) e lcdb@ec00 disabled; backlight pwm-backlight
  disabled; **simple-framebuffer** splash na placa
  (0x90001000, 720x1520, r8g8b8, clocks MDSS + MDSS_GDSC).
- Config (a01q-510-degrau3.fragment = degrau2 + Parte 4):
  VT/VT_CONSOLE/FB/FB_SIMPLE/FRAMEBUFFER_CONSOLE/LOGO CLUT224,
  DRM/DRM_FBDEV_EMULATION/DRM_MSM/DRM_MSM_DSI, QCOM_IOMMU,
  BACKLIGHT_PWM, I2C_QUP, TOUCHSCREEN_GOODIX/EDT_FT5X06.
  PHYs 28/20/14/10/7nm e DP/HDMI_HDCP explicitamente off.
  FONT_TER16x32 pedido mas caiu no olddefconfig (dependência) —
  fbcon usa fonte default.
- Repack degrau3 (repack-510-degrau3.py): --dtb novo,
  dtb_size remendado, cmdline console=null→console=tty0 +
  fbcon=logo-count:1, auto-verificação.
- Docs preparados sem executar: ROTEIRO-1-BOOT-SUPERVISIONADO-
  RAMOOPS.md, CANARIO-PSTORE-V14.md, DECISAO-DTBO-VBMETA.md
  (1º boot só boot; dtbo/vbmeta stock).

## Descobertas que mudam o plano (helpers)
- **PHY do SDM439 é 12nm, não 28nm.** Sem driver PHY/PLL 12nm
  na ACK nem na msm89x7-mainline; placas SDM439 upstream não
  ligam KMS (usam simplefb do splash). KMS real exige backport
  novo: PHY transcrito do downstream 4.9 (128 linhas) + PLL
  portado + painel + LCDB + PWM LPG. Por isso mdss/dsi/phy
  nascem disabled e o fbcon do degrau 3 é simplefb.
- **Painel da unidade desconhecido**: 17 candidatos no DTBO
  (720x1520@60, 3 lanes, RGB888, PWM), timings/DCS minerados;
  identidade só lendo no 4.9 (mdss_mdp.panel=, dmesg, /sys).
  DTBO local é SM-A015F, unidade é SM-A015M; board-id omitido.
- Backlight é PWM LPG (período 100µs = 10kHz, não 100Hz),
  sem WLED; bklight_en = regulator L5. LCDB lab/ibb faixa
  4.6–6.0V, setpoint desconhecido, sem driver na ACK.
- Touch dual-source FT5446@0x38 vs GT1151Q@0x14, unidade
  desconhecida — adiado pro degrau 3.5, nós disabled.
- ION não entra (fbcon/KMS software não precisa); freedreno
  adiado (IOMMU GPU v2 ausente na ACK).

## Erros reais de build
1. DTC: propriedade vdd_l9... após subnós em regulators —
   movida pra antes dos filhos. DTB depois EXIT=0 (warnings
   avoid_default_addr_size no simplefb).
2. merge_config fora da árvore / sem ARCH=arm64 LLVM=1 —
   refeito dentro da árvore com -m + olddefconfig.
3. `bc: not found` — PATH sem toolchain-host/bin; corrigido.
4. Image final: EXIT=0, zero `error:` no log.

## Artefatos (VM, sem binário no git)
- Image-5.10.276-a01q-degrau3: 30,059,008 B
  sha256 d5a771f0588090d136bb5f03811b60906c0e5fe4803472c76971be4a25eb420e
- samsung-a01q-degrau3.dtb: 21,101 B
  sha256 283e7a49d44cbce5a75e476207aab5f14bcbb03bd4ab38c1f6f72418d1c20db5
- boot-a01q-v15-510-gki-degrau3.img: 67,108,864 B (64 MiB)
  sha256 cae9085437d1686717a49fdbbf1aa2908bd541f0b83fe5649c5f612d2ab035e5

## Verified vs unverified
Verified: Image+DTB compilam EXIT=0; boot.img empacota e
auto-verifica (header v2, AVB digest, cmdline tty0, dtb novo);
DTS/patch/fragment reproduzíveis; mineração DTBO/stock local.
Unverified: tudo em aparelho. Simplefb offset/formato são
hipótese do molde olive (SDM439), não provados no ABL Samsung;
KMS não proba (sem PHY12nm/painel/LCDB/PWM); painel/touch/
board-id da unidade desconhecidos; ABL × overlay sem símbolos
desconhecido. **Flash proibido** sem backup TWRP novo fora do
SD formatado, bateria >50%, carregador e ordem explícita.

## Degrau 4 proposto
Charging PMI632 (SMB5+QG) supervisionado ≤1.0A, FV 4.40V teto
do perfil, + identidade da unidade no 4.9 e canário pstore
antes de qualquer boot 5.10. Em paralelo (3.5): backport
PHY/PLL 12nm + driver de painel data-driven + LCDB/PWM LPG
pra KMS de verdade, e touch depois da identidade.
KernelSU continua só no degrau 6.
