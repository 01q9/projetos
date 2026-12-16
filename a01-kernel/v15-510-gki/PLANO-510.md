# Kernel 5.10 pro Galaxy A01 (a01q/SDM439) — plano e viabilidade

Autorizado pela Lizi em 2026-12-15 20:22 -03, por diversão, não pro dia a dia.
20 helpers invocados; 11 entregaram de primeira, 9 caíram em rate-limit (429)
e as frentes que faltavam foram re-disparadas em lote menor e entregaram.
Nada foi flashado, nada no aparelho foi tocado. Sem backup TWRP novo
(o do SD foi perdido em 2026-12-14), flash continua proibido.

## Veredito honesto

**GKI estrito (Image genérica + vendor modules contra KMI): não.**
Não existe árvore 5.10 downstream pra SDM439/MSM8937/SDM429/MSM8953 —
nem Qualcomm, nem Xiaomi, nem Samsung, nem comunidade. O teto da família
é 4.9 downstream e 4.19 comunitário (Mi8937/Mi439, com issues). 5.10
Qualcomm só existe de SM8450 pra cima. Nenhum precedente de GKI 5.10
usável em aparelho pré-GKI foi encontrado.

**5.10 monolítico pragmático (ACK android13-5.10 + drivers built-in,
sem fingir KMI): é o circo viável.** Base `android13-5.10` do common
puro (MGLRU importa num aparelho de 2GB; KMI irrelevante sem módulos
externos), `msm-5.10` da Qualcomm só como doador/referência. Tudo `=y`,
ramdisk único no boot.img header v2 de sempre, sem vendor_boot/init_boot
(o ABL do A01 não lê essas partições; criar seria espaço morto).

## Por que é difícil (síntese dos helpers)

1. **A cola do SoC não existe no 5.10.** GCC, pinctrl, RPMCC/RPMPD, DTS
   do MSM8937/SDM439 só entraram no mainline em 2023–2026 (gcc-msm8917
   estendido; SDM439 é o elo mais tardio, GCC proposto em 2025-11).
   No 5.10 upstream nem `msm8953.dtsi` existia (entrou no 5.18).
   Sem clocks/regulators descritos, nem o `sdhci-msm` faz probe e o
   init não monta /data. Caminho: backportar a cola da árvore
   `msm89x7-mainline` (ativa, cobre 8917/8937/8940/SDM429/SDM439/QM215,
   branch msm89x7/7.1.3) adaptando drift de API, ou portar DTS/clk/
   pinctrl do 4.9 Samsung. Cherry-pick limpo não é.
2. **DTB/DTBO stock não reaproveita direto.** Bindings downstream
   (`qcom,gcc-sdm439`, `qcom,msm8937-pinctrl`, `qcom,rpm-smd`,
   `qcom,qsmmu-v500`, `qcom,hsusb-otg`) não casam com mainline.
   DTB stock vira fonte de dados (endereços, GPIOs, tensões,
   reserved-memory literal — essa parte sobrevive) pra escrever DTS
   novo. DTBO tem que ser regerado mantendo msm-id/board-id, ou o
   overlay não aplica. Primeira tentativa de boot: DTB+DTBO stock
   intocados só como teste de isolamento, sabendo que bindings não
   casam.
3. **Display/GPU:** tela acesa é plausível, Android gráfico é outro
   projeto. Caminho viável é DRM/msm MDP5 + DSI + freedreno GLES
   (a5xx/Adreno 505 coberto; Turnip/Vulkan é só a6xx+, sem planos
   pra a5xx). Transplantar MDSS fbdev+KGSL do 4.9 esbarra em
   ION→dma-heap, fences, IOMMU (<10–15%). KGSL existe no msm-5.10
   mas mira a6xx/a7xx, sem target SDM439. Marco realista inicial:
   fbcon/KMS com renderização por software (50–70% com trabalho de
   DT/painel), bootanimation 20–35%, UI utilizável 10–20%.
   Há relato experimental no próprio A01 (cheip-os) com display
   720×1520 + backlight via KMS software, GPU desligada, SMP
   instável — o painel acende; o gargalo é GPU/Android.
4. **Periféricos:** WiFi via `wcn36xx` + firmware PRONTO (scan/DHCP/
   HTTPS já verificados experimentalmente no A01; qcacld NÃO é
   substituto do Prima/PRONTO). Áudio: ALSA upstream não casa com
   Audio HAL; portar techpack downstream ou deixar morto no
   bring-up. Câmera: morre salvo portar stack downstream inteiro
   (pior custo/benefício). Sensores ADSP: morrem sem ponte nova.
   **Charging PMI632 é prioridade máxima pós-boot** (qpnp-smb5/qg
   downstream ou backport upstream recente; sem isso, bateria/
   health/OTG não confiáveis).
5. **ION é a quebra concreta de userspace:** android12-5.10 desligou
   CONFIG_ION (dma-buf heaps). Blobs de gralloc/câmera/display que
   abrem /dev/ion quebram. No monolítico dá pra reativar/portar ION
   (perde compliance, mantém blob) — provavelmente necessário.
6. **Samsung-ismos:** segurança Samsung (DEFEX/PROCA/FIVE/UH/RKP)
   ninguém porta; todo port desliga e usa SELinux permissive no
   bring-up. O que precisa respeitar é o boot chain: header v2
   idêntico (page 2048, name=msm8937), footer AVB recalculado como
   no repack v13/v14, DTBO/vbmeta/prism/optics stock, cmdline
   intacta (bootdevice=7824900.sdhci, selinux=permissive,
   hardware=qcom). Watchdog sem pet = bite em ~12s e ABL estaciona
   em fastboot — sintoma igual ao loop v7–v10. Portar/stubar
   sec_debug/sec_reboot/sec_param e watchdog cedo.
7. **Cegueira de bring-up:** sem UART, cada falha é chute; logo da
   Samsung é do bootloader e não prova kernel vivo. Marco real é
   evidência de execução (pstore/ramoops, USB enumerando, vibração).

## O que o 5.10 destrava

eBPF nível 5.4+ nativo (bpfloader/netd do Android 15/16 sem backport;
no 4.9 faltam hooks cgroup connect/recvmsg/sendmsg e o resto do
delta), MGLRU (android13-5.10), statx/clone3/openat2/mount_setattr/
io_uring nativos, path_umount nativo (≥5.9, elimina backport do
KernelSU). Kernel novo não sobe FCM nem HAL: VINTF continua cobrando
o vendor velho, e uname 5.10 faz o VINTF cobrar CONFIG_ de kernel
FCM 6 — usar gki_defconfig como base e somar SDM439 `=y`, não portar
o defconfig 4.9 cru.

## KernelSU

Built-in (`CONFIG_KSU=y`), KernelSU-Next branch principal v3.4.2,
manager v3.4.2 da mesma release — troca de manager obrigatória na
prática, e rollback 5.10→4.9 exige reinstalar manager v3.2.0.
LKM pré-compilado só funciona com KMI preservada, que o monolítico
não tem. SUSFS depois, não junto. Primeiro root puro bootando.

## Estimativa honesta (1 pessoa + IA, ritmo diversão)

| Marco | Esforço acumulado | Chance no orçamento |
|---|---|---|
| Compila a Image | 4–12 h | 90–95% |
| Kernel vivo de verdade (log pstore/USB) | 30–100 h | 40–55% |
| Chega no init/ramdisk | 100–300 h | 20–30% (monolítico: 35–50% plausível) |
| Android sobe (boot_completed capenga) | 400–900 h | 5–10% |
| Tela utilizável + WiFi juntos | 700–1.500 h+ | 2–5% |

Compilar é o marco falso: Image genérica compila e não prova nada.
O salto init→Android é onde provavelmente morre (HALs/blobs esperando
interfaces do 4.9).

## Primeiro degrau executado (2026-12-15)

- Árvore clonada shallow: `common-android13-5.10/`, branch
  `android13-5.10-lts`, commit `3a8c2a13132345bd4635d207f13e53524d4f1cb1`
  (2026-12-02, Merge 5.10.276), 1,3 GB em disco.
- Inspeção: VERSION 5.10.276; `gki_defconfig` presente; **zero**
  suporte msm8937/sdm439/msm8953 em DTS/clk/pinctrl (confirmado por
  grep) — exatamente como os helpers previram.
- Tentativa de `make O=out ARCH=arm64 LLVM=1 gki_defconfig`:
  **falhou** com erro exato `/bin/sh: 1: flex: not found`
  (scripts/kconfig/lexer.lex.c, Error 127). VM não tem flex/bison
  e apt não tem candidato (listas vazias). Log em build-attempt.log.
- Toolchain certo é o clang prebuilt do manifest (família
  clang-r416183b/12.0.5 no android12-5.10; conferir o pin do
  android13-5.10), não o clang 23 do sistema. Build enxuto sem
  LTO/CFI/debug: 25–50 min, pico 3–6 GB — cabe na VM. gki_defconfig
  stock com LTO+CFI: link estoura a RAM, evitar.

## Plano em degraus

0. **Toolchain** (próximo passo): obter flex/bison + clang prebuilt
   pinado, gerar .config a partir de gki_defconfig com fragmento
   `a01q-510.fragment` (LTO/CFI/debug off), compilar Image genérica.
   Marco falso, mas destrava o ciclo.
1. **Cola do SoC:** backportar gcc-msm8917/pinctrl-msm8917/rpmpd/
   TSENS/DTS da msm89x7-mainline pra base 5.10; DTS do A01 minerando
   dados do DTB stock (panel, touch, PM8953/PMI632, reserved-memory).
2. **Boot mínimo:** sdhci-msm + eMMC, watchdog pet, ramoops/pstore,
   USB ChipIdea+PHY HS pra adb. Empacotar com repack estilo v13
   (header v2, AVB recalculado, ramdisk/DTB/DTBO stock no primeiro
   teste de isolamento). **Flash só com backup TWRP novo fora do SD
   formatado, bateria >50%, ordem explícita da Lizi.**
3. **Tela:** MDP5+DSI+panel, fbcon/KMS software. GPU freedreno depois.
4. **WiFi wcn36xx + charging PMI632.** Áudio downstream se sobrar fôlego.
5. **Android:** ION reativado ou troca de HALs gráficos
   (drm_hwcomposer+minigbm+Mesa), limpeza de insmod .ko 4.9 do
   init.rc, SELinux permissive → enforcing muito depois.
6. **KernelSU-Next v3.4.2 built-in** só com kernel bootando; manager
   trocado junto, APKs dos dois managers guardados offline.

Rollback em qualquer degrau: TWRP restore só boot (v13/v14 img no
GitHub releases e na VM), bateria >50%. Nunca Magisk nos kernels do
A01. Manager v3.2.0 continua sendo o par dos kernels 4.9.

## Fontes principais

- GKI/KMI/vendor_boot: source.android.com/docs/core/architecture/kernel/generic-kernel-image, stable-kmi, partitions/vendor-boot-partitions
- Sem árvore 5.10 SDM439: github.com/MiCode/Xiaomi_Kernel_OpenSource (olive-q-oss), lineageos.org/Changelog-32 (SM8450=5.10)
- Mainline família: github.com/msm89x7-mainline/linux; LWN 1018348 (MSM8937 inicial 2025), 1052248 (MSS)
- A01 experimental: github.com/cheipstudio-cmyk/cheip-os/issues/264; wiki.postmarketos.org/wiki/Samsung_Galaxy_A01_(samsung-a01q)
- Display/GPU: docs.mesa3d.org/drivers/freedreno.html (Turnip a6xx+)
- WiFi: wireless.docs.kernel.org wcn36xx
- KernelSU-Next: github.com/KernelSU-Next/KernelSU-Next/releases
- Samsung low-end: A12s 5.10 github.com/rsuntk/android_kernel_samsung_a12s-5.10 (com vendor novo, fora da ROM estável); A02s mainline wiki.nura.eco

## Degrau 0 executado (2026-12-15/16)

- Toolchain host compilada do fonte em `toolchain-host/` (sem apt/sudo):
  m4 1.4.19, bison 3.8.2, flex 2.6.4, bc 1.07.1 (+ed/lzip de build).
  Verificado em ambiente limpo; prefixo não pode ser movido (caminho
  absoluto do m4 embutido).
- Config: `gki_defconfig` + `a01q-510-degrau0.fragment` via
  merge_config.sh + olddefconfig. Sem LTO/CFI/debug/BTF/KASAN/UBSAN/
  IKHEADERS/MODULE_SIG/WERROR. Avisos de merge esperados (símbolos que
  caem por dependência).
- Compilador usado: clang 14.0.6 upstream (RHEL) + LLD 14.0.6, LLVM=1,
  -j4. Desvio documentado: o pin oficial do android13-5.10 é
  clang-r450784e (14.0.7, build.config.constants); a VM tem o
  clang-google r450784d (14.0.6, mesma base llvm 4c603efb) já extraído,
  que é o caminho preferido pra próximo build. O upstream compilou sem
  erro; reprodutibilidade estrita com o manifest fica pendente.
- Build interrompido uma vez por restart da VM (~1501 objetos), retomado
  incremental com o mesmo compilador. **EXIT=0.**
- Image: `Image-5.10.276-a01q-degrau0`, 25.135.112 B, sha256
  `e4bdbf4a046afc7601e9afa341c5fb44516e60d3629778bc8b13b5d80802d8b6`,
  `Linux kernel ARM64 boot executable Image, little-endian, 4K pages`,
  versão embutida 5.10.276 SMP PREEMPT.
- boot.img experimental: `boot-a01q-v15-510-gki-degrau0.img`,
  67.108.864 B (64 MiB), sha256
  `18fc1cacf041013e0da77595800fa7f0248038f01253b65ab7344b70e68b7ce7`,
  via `repack-510.py` (doador v14: ramdisk+DTB+cmdline, header v2,
  AVB recalculado, Image gzipada p/ 10.958.565 B). Auto-verificação do
  script passou. **Não testado, esperado não bootar** (sem cola SDM439,
  DTB stock não casa). Flash proibido sem backup TWRP novo fora do SD
  formatado, bateria >50% e ordem explícita da Lizi. Rollback: TWRP
  restore só boot v13/v14.
- Release GitHub: NÃO criada. O helper atual não sobe asset
  (uploads.github.com fora dos hosts registrados da credencial, sem
  corpo binário). Artefatos locais com hash acima; publicar exige
  registrar o host no fluxo seguro com aprovação da Lizi. Fonte/docs
  sobem em `a01-kernel/v15-510-gki/` sem binário no git.
- Pesquisa degrau 1 adiantada pelos helpers: DEGRAU1-GCC-RPMCC.md,
  DEGRAU1-PINCTRL-REGULATOR.md, DEGRAU1-DTS-MINERACAO.md (DTB stock são
  2 FDTs concatenados, placa de referência SDM439 MTP; painel/touch/
  bateria vivem no DTBO — minerar DTBO é próximo passo),
  DEGRAU1-WATCHDOG.md, DEGRAU-ION.md (ION existe na ACK, ABI v2 vs
  legado MSM), DEGRAU-CHARGING-PMI632.md, DEGRAU-KERNELSU.md.

## Degrau 1 executado (2026-12-16)

30 helpers + coordenador. Cola do SDM439 integrada na ACK 5.10 e
compilando: GCC (`qcom,gcc-sdm439`), RPMCC (SDM439 usa
`qcom,rpmcc-sdm429`), RPMPD (`qcom,sdm439-rpmpd`), regulators RPM
PM8953, pinctrl-msm8917, watchdog com takeover/pet cedo, TSENS
compatible, DTS novo `msm8937.dtsi`+`sdm439.dtsi`+`samsung-a01q.dts`
(board-id omitido, não confirmado pro SM-A015M) e fragmento
`a01q-510-degrau1.fragment`. Patch completo em
`degrau1/0001-degrau1-cola-sdm439.patch`; relatório em
`degrau1/RELATORIO-DEGRAU1.md`.

Build `Image + samsung-a01q.dtb` EXIT=0 (interrompido 1x por restart
da VM, retomado incremental; erro real corrigido:
`of_device_get_match_data` sem `<linux/of_device.h>` no GCC).
Image 27.556.352 B sha256
`c353b3fe36edb7669eac94db80f8446a02b54be528b1ed4256d8bf2f1157efbb`;
DTB novo 7.632 B sha256
`87c01e575e7c38027e0ee336c1b79b116dc7b85daba3cc269d46acc79d104a0f`;
boot.img degrau1 67.108.864 B sha256
`87dce16b71a913c590901d64ff4d10dde4ce5371a79c12ab6fb93f65aae92f91`
(header v2, ramdisk/cmdline do v14, DTB novo, AVB recalculado).
**Não testado, esperado ainda não bootar até init** (periféricos
disabled no DTS). Flash proibido sem backup TWRP novo fora do SD
formatado, bateria >50% e ordem explícita da Lizi. Degrau 2:
ramoops/leitor, eMMC+regulators, USB adb, SPMI/charging.

## Degrau 2 executado (2026-12-16)

30 helpers + coordenador. Boot mínimo enxergável compilando:
ramoops stock @9fb00000 (leitor = v14), eMMC+SD ligados sem CQE,
regulators PM8953 filhos mínimos, SPMI filhos (pon/rtc/vadc/adc5/
temp-alarm/gpio/mpp/sdam; charger fora), USB ChipIdea peripheral
+ femtoPHY 28nm (correção do ULPI do degrau 1), UART ligado,
TSENS 11 zones hot, POWER_RESET_MSM, PANIC_TIMEOUT=0. Patch
incremental `degrau2/0002-degrau2-boot-minimo.patch`, fragmento
`a01q-510-degrau2.fragment`, relatório `degrau2/RELATORIO-DEGRAU2.md`.
Image+DTB EXIT=0 zero warning; Image 29.067.776 B sha256
584c09341526dea046a7385becef4e7ee9c22cfacc8ccb6da67e5506aa228bd8;
DTB 16.933 B sha256
29a222afd950be714dae86834fa4708c540a2a493178806db5425f81722cd2bd;
boot.img 67.108.864 B sha256
c959b672b37851bdb787d9a0b953dd81ada963274d8ed5873528a1fdfa452efc.
Não testado, nada flashado. Flash proibido sem backup TWRP novo
fora do SD formatado, bateria >50% e ordem explícita da Lizi.
