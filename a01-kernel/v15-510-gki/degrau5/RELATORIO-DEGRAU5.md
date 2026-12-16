# Degrau 5 — Android userspace: ION legado + config (2026-12-16)

Seguindo "só pare no ultimo degrau". **Nada flashado, aparelho
intocado, Android não provado** — kernel ainda nem bootou.
Degrau 5 aqui é deixar o kernel pronto pro userspace:
shim ION ABI legada MSM + config Android completa.
HAL/init/gráfico dependem de vendor/userspace e do painel
identificado (degrau 3.5), registrados como bloqueio honesto.

## Build

clang/LLD 14.0.6, -j2, incremental sobre out-degrau3.5
(rebuild grande: config mexeu em namespaces/debugfs).
Erros reais no caminho, registrados na issue #9:
1. `mv: cannot move kernel/irq/.tmp_chip.o` — corrida de FS
   na cópia do out-*; rebuild resolveu.
2. `ion_msm_compat.c:328: use of undeclared identifier
   'POOL_FORCE_ALLOC'` — `CP_*/` no comentário fechava o
   comentário; corrigido pra `CP_x/`. Warning de declaração
   após statement em ion.c corrigido junto.
Final: **EXIT=0, 0 warnings**, `ion_msm_compat` no System.map.

| artefato | tamanho | sha256 |
|---|---|---|
| Image-5.10.276-a01q-degrau5 | 30.943.744 B | `ce4fa47d22046bd9b79957c9488699c899fd244040dbc0b6b86eaf96acd78a5d` |
| samsung-a01q-degrau5.dtb | 24.959 B | `6f19bab27c8bf114584ff548463d6f8591ffe479786b102fd59b00551fad850a` |
| boot-a01q-v15-510-gki-degrau5.img | 67.108.864 B | `42b07fba9a7cdc0683e0caea52a529a4820c0c9260e808cd2ab2ad8f40b20e03` |
| a01q-510-degrau5.fragment | — | `f912101713f3938398eba7bfd05939cbe4c45965a858187efe207492c904d0ee` |
| 0005-degrau5-android-ion-legado.patch | 837 linhas, 4 arquivos | `cf7baa0f5195d164669c8929b019612c113378fb4022ba3ac406670077c40321` |

## O que entrou (6 helpers)

- **Shim ION legado MSM** (`ion_msm_compat.c`, 770 l.):
  ALLOC/FREE/MAP/SHARE/IMPORT/SYNC/CUSTOM cache da ABI
  4.9 handle-based sobre o ION v2 fd-based da ACK;
  máscara 25→system, 27/19/8→CMA por nome. Secure/CP
  é fingido (aloca, não protege) — dito na frente.
- **Config Parte 8** (19 símbolos novos): ION+heaps,
  DMABUF_HEAPS system/CMA, UDMABUF, TMPFS_XATTR/ACL,
  CGROUP_DEVICE/PIDS, POSIX_MQUEUE+IPC_NS, USER_NS,
  PID_NS, DEBUG_FS+SW_SYNC (só bring-up), ZRAM.
  Zero `=m`.
- Frentes de pesquisa registradas em staging: init/HAL
  (bloqueador nº1: qseecom/keymaster wait antes do
  /data; gráfico allocator/composer blob vs DRM),
  gráfico (DRM/msm+freedreno a5xx+hwcomposer/minigbm;
  GPU sem nó, A505 fora da gpulist, IOMMU GPU v2 sem
  driver, zap incerto), SELinux/VINTF (permissive só
  em userdebug; conferir ro.build.type; target-level
  do manifest manda), DTS Android (reserved-memory
  completa, consumidores ausentes).

## Verificado / não verificado

Verificado: compila EXIT=0, símbolos no .config final,
boot.img self-verify, patch incremental limpo.
Não verificado: boot, init, /data, zygote, SF, blob
alocando no shim, cache, keymaster, GPU. Próximo e
último: degrau 6 KernelSU-Next v3.4.2 built-in.
