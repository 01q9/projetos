# Degrau 3.5 — DSI PHY/PLL 12nm + painel + LCDB + PWM LPG (2026-12-16)

Seguindo "só pare no ultimo degrau". **Nada flashado, aparelho
intocado.** KMS continua **não provado**: drivers integrados e
compilando, mas nós mdss/dsi/phy/painel/LCDB/backlight seguem
`disabled` de propósito — painel da unidade (17 candidatos,
DTBO SM-A015F ≠ SM-A015M) e setpoint LCDB desconhecidos até a
identidade no kernel 4.9. Ligar com compatible chutado é o
risco físico (bias lab/ibb). fbcon segue simple-framebuffer.

## Build

clang/LLD 14.0.6, incremental sobre out-degrau4, -j2.
merge+olddefconfig EXIT=0; símbolos novos =y
(`DRM_MSM_DSI_12NM_PHY`, `DRM_PANEL_SAMSUNG_A01Q`,
`PWM_QTI_LPG`, `REGULATOR_QPNP_LCDB`).
1ª tentativa EXIT=2: `dsi_pll_12nm.c:571` `.determine_rate`
com assinatura de round_rate — corrigido pra `.round_rate`
(como o 28nm), registrado na issue #9.
2ª tentativa **EXIT=0, 0 warnings**.

| artefato | tamanho | sha256 |
|---|---|---|
| Image-5.10.276-a01q-degrau3.5 | 30.202.368 B | `917b2108816401a656c2bea92327c3f36197d5c24780b50cac998e61d14ebbb2` |
| samsung-a01q-degrau3.5.dtb | 24.959 B | `6f19bab27c8bf114584ff548463d6f8591ffe479786b102fd59b00551fad850a` (igual ao degrau 4: nós novos disabled) |
| boot-a01q-v15-510-gki-degrau3.5.img | 67.108.864 B | `a6018f6d128ecf09d20af2f034a6a89c4548f210515259617ff9741520fced09` |
| a01q-510-degrau3.5.fragment | — | `d9161ec8712cba15b803ee41b961e1c4008bf5b43ec8faa52b09a2053325f858` |
| 00035-degrau3.5-dsi12nm-painel-lcdb-pwm.patch | 5.594 linhas, 21 arquivos +5388/-8 | `f21194a27203060f9ba6013a8873fe1e6217e80f4139f529bff471372f1e2cc6` |

## O que entrou (16 helpers, 2 ondas)

- **DSI PHY 12nm** (`dsi_phy_12nm.c`, 237 l.): transcrição
  downstream, compatible `qcom,dsi-phy-12nm`, timings de
  8 bytes vindos do DT do painel identificado.
- **DSI PLL 12nm** (`dsi_pll_12nm.c`, ~883 l.): VCO
  1,0–2,0 GHz de ref 19,2 MHz; pros painéis 720×1520@60
  3 lanes, byte=pixel 83,5–89,0 MHz, post_div 4.
- **Painel data-driven** (`panel-samsung-a01q.c`, 2.466 l.):
  17 desc, init/off extraídos mecanicamente dos blobs
  DTBO com sha256 por tabela, nenhum painel escolhido.
  Nó na placa disabled com compatible que não casa.
- **LCDB PMI632** (`qpnp-lcdb-regulator.c`, 1.004 l.):
  perfil fixo, setpoint por read-back, sem tensão
  inventada; nó detalhado disabled.
- **PWM LPG PM8953** (`pwm-qcom-lpg.c`, 686 l.): backlight
  é PM8953 pwms@bc00 canal 0 (não PMI632), 10 kHz stock.
- IOMMU/clocks GCC de display já estavam prontos
  (frentes 09/10); touch dual-source FT5446/GT1151Q fica
  fora até identidade, não bloqueia KMS.

## Verificado / não verificado

Verificado: compila EXIT=0, patch incremental limpo,
boot.img self-verify, tabelas de painel com roundtrip
sha256, LCDB/painel compilados isolados pelos helpers.
Não verificado: tudo em aparelho — PLL lock, HSTX,
init do painel real, bias lab/ibb, brilho PWM, KMS
fbcon, conflito simplefb. Destrava com: backup TWRP
novo + identidade no 4.9 (painel/touch/bateria) +
ordem de flash dela. Próximo: degrau 5 (Android/ION).
