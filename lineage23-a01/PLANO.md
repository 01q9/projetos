# Plano de porte — LineageOS 23 unofficial, Galaxy A01 SM-A015M (a01q)

Data: 2026-12-13. Status: **plano + esqueleto. Nada buildado, nada testado, nada flashado.**

## Baseline (skill legacy_android_kernel_userspace)
- Aparelho: SM-A015M, codename `a01q`, SDM439 (família msm8937), 2 GB RAM, Adreno 505.
- Rodando: LineageOS 22 unofficial / Android 15 (`22-20260705-UNOFFICIAL-a01q`),
  kernel 4.9.227, vendor patch 2022-03-01, baseband Unknown, disco descriptografado.
- Kernel nosso v13-clean-ksu-modern (base ifoodplayer android_kernel_samsung_a01q,
  stock config + Flatpak mínimo + KernelSU-Next v3.2.0-legacy/33129) bootou 2026-12-13.
  Um boot não é prova completa de known-good (lição v7).
- Recovery: TWRP 3.7.0_12-smiley. Backup TWRP prism/boot/recovery/data no SD.
- Rollback (papel): força Volume-+Power 10s; TWRP Volume++Power (solta Power no logo,
  mantém Volume+), SD, carregador; kernel-only = restore só boot; total =
  prism/boot/recovery/data (data sobrescreve); Format Data + restore = último recurso;
  bateria >50% antes de flash/restore. Sem TWRP: dwn + odin4 de outro host, firmware exato.
- WiFi-only na prática (gaveta SIM danificada): telefonia fora do caminho crítico.

## Achados de pesquisa (XDA/Reddit/GitHub)
1. **Não há device tree LineageOS pública mantida pro a01q** encontrada no XDA/GitHub.
   XDA do A01 é quase só TWRP + GSI (ex.: thread GSI SM-A015, crDroid/Arrow/LOS19.1 GSI;
   existe thread "[ROM][13][UNOFFICIAL] LineageOS 20 for Samsung Galaxy A01 (SM-A015M/F)"
   citada em índices do XDA). Reddit: sem documentação útil de porting pro a01q.
   A LOS22 que roda no aparelho veio de lugar aleatório (Telegram) — **a árvore dela
   não é pública/conhecida; o porte começa extraindo do aparelho/zip, não clonando tree pronta.**
2. **Prova de conceito SDM439 + kernel 4.9 + Android 16 existe:** família Xiaomi Mi439
   (Redmi 7A pine, Redmi 8 olive, 8A olivelite...) teve LineageOS 23 oficial.
   É a referência de patches (device/xiaomi/mi439-common, kernel msm8937) — mas é Xiaomi,
   não Samsung: vendor, sepolicy, DTBO e blobs do a01q são outra história.
3. LineageOS 23.0 = Android 16 (QPR0, jun/2025), branch `lineage-23.0`,
   repo init `-u https://github.com/LineageOS/android.git -b lineage-23.0 --git-lfs`.
   Samsung na lista inicial 23.0: S10/Note10/S20FE/A21s etc. — nada de A01.
4. APEX/gráficos/Wi-Fi/áudio: não são bloqueadores conceituais se reaproveitar
   kernel+vendor que já rodam na LOS22; risco é HAL AIDL/sepolicy/VNDK do Android 16
   contra blobs de vendor Android 10/11.

## Viabilidade na VM
- VM: 4 vCPU, 7,8 GB RAM, 132 GB livres (150 GB total).
- Build completo LOS23: repo sync ~100+ GB, out dezenas de GB, ccache idem;
  RAM recomendada 16 GB+ (link final/soong estoura 8 GB). **VM atual não comporta
  build completo com folga** — sync pode caber raspando sem ccache, build tende a
  morrer no link ou levar muitas horas com swap.
- Mitigações: clone raso (`--depth=1`), sem ccache ou ccache pequeno, `-j3`,
  swapfile grande, build só `bootimage`/`systemimage` por etapas, ou máquina externa.
  Decisão de máquina é da Lizi antes de syncar qualquer coisa.

## Estratégia de porte (uma variável por vez)
Degrau 0 — Extrair baseline do aparelho (sem flash): getprop completo, fstab,
  `/vendor/etc/vintf/manifest.xml`, lista de HALs, tamanhos de partição,
  boot.img atual (header/páginas/cmdline), proprietary-files a partir do LOS22.
Degrau 1 — Device tree a partir do Mi439-common + fatos do a01q (esqueleto já em
  `device/samsung/a01q/`), vendor blobs extraídos do LOS22, kernel ifoodplayer v13.
Degrau 2 — `lunch lineage_a01q-userdebug` + build só de imagens; corrigir erros de
  build system/HAL removida/sepolicy um a um, registrando cada um.
Degrau 3 — Primeiro boot: esperar bootloop/fastbt01; log via pstore/dmesg/logcat
  se subir init; uma correção por imagem, hipótese ranqueada, sem anunciar causa.
Degrau 4 — Checklist ordenado: boot → tela/toque → Wi-Fi → áudio → câmera →
  root (KernelSU manager v3.2.0/33129, nunca atualizar pro 3.4.2) → uso sustentado.
  Telefonia/modem: fora do escopo inicial.

## Bloqueios esperados (hipóteses, não fatos)
1. Vendor blobs antigos x VNDK/HAL AIDL Android 16 (gralloc/composer, audio, camera).
2. Sepolicy Samsung + permissive herdado; enforcing é trabalho posterior.
3. BPF/eBPF e config de kernel 4.9 x requisitos Android 16 (Mi439 já resolveu p/ Xiaomi).
4. AVB/vbmeta/DTBO Samsung — reaproveitar empacotamento que já bootou (v13).
5. RAM 2 GB: low_ram config, zram, sem GApps pesado; desempenho é circo, não meta.
6. Disco/RAM da VM pro build (acima).

## O que já existe aqui
- `device/samsung/a01q/` esqueleto (AndroidProducts, lineage_a01q.mk, device.mk,
  BoardConfig.mk com TODOs de verificação, fstab placeholder — NÃO flashar).
- `local_manifests/a01q.xml` esqueleto com TODOs de árvores.
- `TEST-CHECKLIST-lineage23-a01.md` (helper) — checklist de teste/rollback.

## Adendo (helper blockers Samsung, 2026-12-13)
- Correcao: vendor final do a01q e Android 12 / One UI Core 4.1 (API 31), nao 10/11.
  Blobs do 12; gap de 4 versoes pro 16. Quem passou pelo Android 15 ja pagou o
  custo pos-VNDK; 15->16 e shim/auditoria incremental.
- Precedente direto: Palm PVG100 (msm8937, Adreno 505) rodando Lineage 23.2/Android 16
  com HALs compiladas da tree unificada Xiaomi msm8937.
- Sem fingerprint no A01 (so face unlock 2D): remover HAL/feature, nao-blocker.
- Recovery dedicado non-A/B (TWRP na particao recovery); TrebleDroid lista A/B,
  contradicao a confirmar com ro.build.ab_update no aparelho.
- Dynamic partitions nativas (lancou Android 10); constraint e tamanho do super
  (16/32GB) - rota GSI deletava logica product via fastbootd pra caber.
- AVB: reusar vbmeta patcheado ja provado, nao gerar novo com chaves do build 16.
- DTBO: confirmar existencia no by-name; se houver, manter stock casado com kernel 4.9.
- Sepolicy: vendor API 202504 no Android 16; permissive no bring-up, enforcing por AVC.
- Camera (sensor/chromatix Samsung) e RIL secril: maiores atritos apos vendor generico.

## Adendo viabilidade VM (helper, 2026-12-13)
- Oficial LOS21+: 64GB RAM, 400GB livres (wiki). AOSP: ~250GB checkout + 150GB build.
- Conta realista 1 aparelho: source shallow 80-120GB + out 60-120GB + swap 24-32GB
  = 164-272GB. VM tem 132GB livres: sync sozinho pode encher o disco.
- Minimo pratico: ~250GB livres; confortavel 400GB + ccache.
- RAM 7,8GB: Soong/Metalava/R8/LLD estouram; tentativa exigiria zram 16-24GB +
  swapfile 24-32GB (40-56GB virtual), -j2, thrashing pesado.
- Tempo se disco expandido: sync horas; primeiro build 18-36h+ com OOM/retomadas.
- Branch atual citada: lineage-23.2. Jack irrelevante (Soong/Kati/Ninja).
- Veredito: NAO iniciar build completo nessa VM; expandir disco/RAM ou maquina externa.

## Adendo Android 16 / kernel (helper, 2026-12-13) - BLOQUEIO PRINCIPAL
- Portar pra lineage-23.2 (Android 16 QPR2); 23.0 EOL, sem 23.1 publico.
  Lunch: lineage_a01q-bp4a-userdebug (token bp4a; 22.x era ap2a).
- KERNEL e o bloqueio principal: Android 16 exige eBPF nivel 5.4; LineageOS so
  shipa backports 1:1 ate 4.14; aparelhos 4.4/4.9 ficam capados no 22.2 oficial.
  Porte real 4.9->23.2 (Pixel 3a) precisou: MADV_WIPEONFORK (4.14+, bionic aborta
  sem), cpuset_v2_mode (4.17+, init fatal sem), SELinux allowxperm (policy 0x03).
  Ou seja: kernel a01q 4.9 precisa backports serios, nao so config. (Mi439/Palm
  mostram que da, mas com trabalho de kernel - nao e gratis.)
- VINTF: FCM 202504 novo, mas NAO bumpar target-level/shipping API: manter FCM
  original (Android 12 = nivel 6) mantem HALs HIDL/blobs legais. Auditar manifest:
  HIDL power-stats/health-storage sumiram de todas as matrizes no 16.
- Sepolicy 202404->202504, genfs labels versionados; churn anual esperado.
- Build: Android.mk quase banido, converter modulos device/vendor pra Android.bp;
  copiar common tree 23.2 que funciona > patchear 22.2. VNDK ja era (15): shims
  hardware/lineage/compat (ex. libtinyxml2-v34 quebrou camera blob no porte 4.9).
- Remover start precoce de netd no init rc: Android 16 sobe netd em bpf-progs-loaded.
- 16KB page size: nao-problema pra legacy 4KB.
- Primeiro boot 16 faz upgrade de /data; downgrade pra 22.2 no mesmo data falha.

## Adendo exemplos legado (helper, 2026-12-13)
- Mi439: SDM439/Adreno505/2-3GB/kernel4.9, blobs Android 10, LOS 22.2 -> 23.0
  oficial, wiki documentou 23.2; hoje nao mantido. Mesmo SoC do A01 ja no 16.
- Mi8917 (msm8917/8937): branches 22.2/23.0/23.2; arvore mithorium-common
  (MSM8937+SDM439) e a referencia natural de device tree/kernel config.
- Pixel 3a sargo 23.2 unofficial kernel 4.9.337 enforcing: kernel ja tinha BPF 5.4.
- Nexus 5 hammerhead 23.2 Go 2GB kernel 3.4 eBPF backportado; Nexus 5X 22.2;
  Galaxy A5/A7 2017 22.2 kernel 3.18 backports eBPF/cgroupv2/PSI/binderfs.
- Config BPF minimo: BPF, BPF_SYSCALL, CGROUP_BPF, NETFILTER_XT_MATCH_BPF,
  INET_UDP_DIAG (+BPF_JIT) - em 4.9 nao basta config, e backport de subsistema.
- Commits sargo: MADV_WIPEONFORK d2cd9ede6e19+df3735c5b40f+93949bb21b52;
  cpuset_v2_mode e1cba4b85daa+b8d1b8ee93df+fixes; SELinux allowxperm parse/descarta.
- Gralloc: manter HAL QCOM legado mithorium; TARGET_GRALLOC_HANDLE_HAS_RESERVED_SIZE
  se display HAL esperar reserved_size. Audio: manter HIDL 6.0/7.x wrapper legado.
- Leitura A01: (1) eBPF 5.4 no 4.9, (2) 3 patches boot A16, (3) tree mithorium-common
  + blobs Samsung Android 12 + shims VNDK. Low-RAM: Go/sem GApps, margem zero.

## Adendo arvores a01q reais (helper, 2026-12-13) - CORRECAO IMPORTANTE
- EXISTEM arvores lineage-22.2 (Android 15): Axel37733, sobre ifoodplayer.
  device: github.com/Axel37733/android_device_samsung_a01q (20/21/22.2, "Vendor VNDK32 Booted")
  vendor: github.com/Axel37733/android_vendor_samsung_a01q (vendor-tree, 22.2)
  kernel: github.com/Axel37733/android_kernel_samsung_msm8937 (20/21/22.2, base 4.9)
  LOS22 do aparelho quase certamente deriva desse trio.
- Experimental: Axel37733 kernel 4.19 A01/M01 branch lineage-24 (nao verificado).
  Se 4.19 bootar, eBPF backport fica muito mais viavel que no 4.9.
- ifoodplayer original: device 17.1/19.1/20, vendor proprietary 10-64/12.1-64/13-64,
  kernel 17.1/19.1/KernelSU (base dos kernels v11-v13). TWRP: smiley9000 tree.
- Issue conhecido 22.2: patch ClatCoordinator ou system_server aborta verifyClatPerms
  no 4.9; commit recente remove patch contradizendo README - verificar antes de buildar.
- Plataforma: arm_binder64 / VNDK32 (apps 32-bit, binder 64); vendor *-64 e
  64-bit-ificacao comunitaria. Confirmar ABI real no aparelho antes do BoardConfig.
- Sem lista publica works/broken da 22.2 alem de "boota VNDK32".
