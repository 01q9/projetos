# Degrau ION — kernel 5.10 pro A01 (a01q/SDM439)

Pesquisa somente leitura, 2026-12-15. Nada compilado, nada editado na árvore,
nada tocado no aparelho. Fontes locais: ACK `common-android13-5.10/`
(android13-5.10-lts @ `3a8c2a13`, 5.10.276, o mesmo do PLANO-510.md) e, pra
comparação 4.9, a fonte do v13 em
`~/workspace/a01-kernel-v13-clean-ksu-modern/kernel-src/` (4.9.227,
`CONFIG_ION=y` + `CONFIG_ION_MSM=y` no `config-v13-final`).
Não há árvore 5.4 local; o que se afirma do 5.4 vem da documentação do AOSP
citada no fim e está marcado como tal.

## Veredito curto (corrige uma premissa do plano)

**O ION não foi removido da árvore 5.10. Ele está lá, completo, só desligado
no `gki_defconfig`.** O PLANO-510.md diz "android12-5.10 desligou CONFIG_ION"
— verdade no sentido de config (o AOSP confirma: desativado em 2021-03-01 na
branch android12-5.10), mas o driver continua na ACK android13-5.10 e o
`kernel/configs/android-recommended.config:84` ainda traz `CONFIG_ION=y`.
Quem removeu o ION foi o mainline (staging, 2020-10, já fora do 5.11); a ACK
manteve a cópia dela. Ou seja: **não precisa portar ION do 5.4 — ele já veio
junto.** O problema real é outro e mais sutil: o ION que veio é o de **ABI v2**
(pós-reforma), e os blobs do A01 falam a **ABI legada MSM do 4.9**. Ligar
`CONFIG_ION=y` cria `/dev/ion`, mas provavelmente não faz o gralloc velho
alocar. Detalhe abaixo.

## 1. O que existe na árvore local

### Driver e Kconfig

- `drivers/staging/android/ion/` — core completo: `ion.c` (519 linhas),
  `ion_buffer.c`, `ion_dma_buf.c`, `ion_heap.c`, `ion_private.h`,
  `ion_trace.h`. Não é em `drivers/dma-buf/` (lá mora o substituto, §4).
- `drivers/staging/android/ion/Kconfig:2` — `menuconfig ION`, bool,
  `depends on HAS_DMA && MMU`, `select GENERIC_ALLOCATOR` +
  `DMA_SHARED_BUFFER`. É incluído por `drivers/staging/android/Kconfig`
  dentro de `if ANDROID` (e `CONFIG_ANDROID=y` já está no gki_defconfig:572,
  `CONFIG_STAGING=y` na linha 543).
- Heaps em `drivers/staging/android/ion/heaps/`: **só dois tipos** —
  `ION_SYSTEM_HEAP` (`ion_system_heap.c` + `ion_page_pool.c`) e
  `ION_CMA_HEAP` (`ion_cma_heap.c`, `depends on ION && DMA_CMA`;
  `CONFIG_DMA_CMA=y` já está no gki_defconfig:681, `CONFIG_CMA=y` na 124).
  Ambos tristate, nenhum default — ligar `CONFIG_ION=y` sozinho dá um
  `/dev/ion` **sem heap nenhum**; precisa ligar os heaps também.
- `/dev/ion` é misc device criado em `ion_device_create()`
  (`ion.c:482-519`, `subsys_initcall`, nome `"ion"`), com debugfs em
  `/sys/kernel/debug/ion` e sysfs `total_heaps_kb`.
- API in-kernel exportada: `ion_alloc()`/`ion_free()` (retornam `dma_buf*` /
  `ion_buffer*`), `ion_query_heaps_kernel()`, `__ion_device_add_heap()` /
  `ion_device_remove_heap()` (`ion.c:40,46,95,399,423`). Nenhum consumidor
  real na árvore fora do próprio staging (grep em `drivers/` só achou
  falsos positivos de substring; `drivers/misc/fastrpc.c` casa com o padrão
  mas é o FastRPC genérico, não o do SDM439).

### UAPI (ABI v2)

`include/uapi/linux/ion.h` (150 linhas) + `include/linux/ion.h` (419):

- Tipos de heap: só `ION_HEAP_TYPE_SYSTEM=0`, `ION_HEAP_TYPE_DMA=2`
  (CMA), faixa custom 16–31. **Sem carveout, sem chunk, sem system_contig,
  sem secure** (grep por carveout/chunk/secure no diretório só acha um
  comentário em `ion.c:283`).
- IDs atribuídos pelo core (`ion_assign_heap_id()`, `ion.c:262-307`):
  system é **forçado id 0** (máscara `1<<0`); heaps DMA/CMA pegam ids 1–8;
  custom 9–31. Heap pode pré-escolher id dentro da faixa do tipo, exceto
  system, que não pode.
- Ioctls: **só três** — `ION_IOC_ALLOC` ('I',0), `ION_IOC_HEAP_QUERY`
  ('I',8), `ION_IOC_ABI_VERSION` ('I',9, retorna 2, `ion.c:30`). Qualquer
  outro cai em `-ENOTTY` (`ion.c:190-216`). `compat_ioctl = compat_ptr_ioctl`
  (`ion.c:224`), então blob 32-bit usa a mesma struct.
- `struct ion_allocation_data` v2: `{ __u64 len; __u32 heap_id_mask;
  __u32 flags; __u32 fd; __u32 unused; }` — 24 bytes, **aloca e já devolve
  fd de dma-buf**. Sem campo `align`, sem handle.
- Flags: só `ION_FLAG_CACHED=1` definido no UAPI.

### Config atual

`arch/arm64/configs/gki_defconfig`: **sem nenhuma linha ION** (nem
`# CONFIG_ION is not set` — simplesmente ausente, default n). Em compensação
traz `CONFIG_DMABUF_HEAPS=y` + deferred-free + page-pool (linhas 537-540),
mas **não** `CONFIG_DMABUF_HEAPS_SYSTEM` nem `CONFIG_DMABUF_HEAPS_CMA` —
no GKI esses eram módulos vendor, então nem `/dev/dma_heap/system` existe
com o defconfig puro. Os fragmentos locais já registram isso:
`a01q-510.fragment:23-25` e `a01q-510-degrau0.fragment:101-104` têm
`# CONFIG_ION=y` comentado esperando este degrau.

## 2. O que foi removido vs 4.9 (e vs 5.4)

Comparação direta com a fonte 4.9 do v13:

| Item | 4.9 MSM (A01 hoje) | 5.10 ACK local |
|---|---|---|
| Core | `drivers/staging/android/ion/` + `msm/` (`msm_ion.c`, compat) | mesmo diretório, **sem `msm/`**, sem compat_ion |
| Config | `CONFIG_ION=y` + `CONFIG_ION_MSM=y` (ION depende de ION_MSM!) | só `CONFIG_ION` + heaps; `ION_MSM` não existe |
| Tipos de heap | SYSTEM, SYSTEM_CONTIG, CARVEOUT, CHUNK, DMA, CUSTOM + MSM: SECURE_DMA, SYSTEM_SECURE, HYP_CMA, SECURE_CARVEOUT (`include/uapi/linux/msm_ion.h`) | SYSTEM, DMA(CMA), CUSTOM genérico |
| Arquivos de heap | system, system_secure, carveout, chunk, cma, cma_secure, page_pool, `ion_of.c` (parse DT) | system, cma, page_pool. **Sem parse de DT** (nenhum `compatible` no diretório) |
| Ioctls | ALLOC, FREE, MAP, SHARE, IMPORT, SYNC, CUSTOM + MSM via CUSTOM/`'M'`: CLEAN_CACHES, INV_CACHES, CLEAN_INV_CACHES, PREFETCH, DRAIN | ALLOC, HEAP_QUERY, ABI_VERSION |
| Struct ALLOC | `{ size_t len; size_t align; u32 heap_id_mask; u32 flags; int handle; }` = 32 B (64-bit), devolve **handle**, fd vem depois via MAP/SHARE | 24 B, devolve **fd** direto |
| IDs de heap | fixos MSM: system=**25**, CP_MM/secure=8, QSECOM=27, QSECOM_TA=19 etc.; máscara = `1<<id` | system=**0**, CMA=1–8, custom=9–31 |
| Flags | CACHED, CACHED_NEEDS_SYNC, CP_* (bits 17–30), SECURE (bit 31), POOL_FORCE_ALLOC | só CACHED no UAPI |
| Modelo | cliente/handle (`ion_client_create`, `msm_ion_client_create`) | sem cliente; buffer = dma-buf desde o nascimento |

Consequências práticas das três quebras, em ordem de gravidade:

1. **O número do ioctl muda.** `_IOWR('I',0,struct)` embute o tamanho da
   struct: 32 B (4.9) vs 24 B (5.10) = comandos diferentes. Blob que chama
   o ALLOC legado nem casa no `switch` do `ion_ioctl()` → `-ENOTTY`
   (e ainda há o teto `_IOC_SIZE(cmd) > sizeof(data)` em `ion.c:175`).
   Não é "aloca do heap errado", é "não aloca".
2. **A máscara de heap muda de significado.** Mesmo um blob recompilado pra
   struct nova pedindo `1<<25` (system MSM) não acha heap nenhum: system
   virou bit 0. Idem secure `1<<8` cairia, se cair, num heap CMA qualquer.
3. **FREE/MAP/SHARE/IMPORT/SYNC/CUSTOM somem.** Quem usa handle + MAP pra
   mmap, ou CLEAN_INV_CACHES manual (câmera/display MSM fazem), recebe
   `-ENOTTY`. Na ABI v2 o mmap é direto no fd e cache é via
   dma-buf begin/end_cpu_access — o blob velho não sabe disso.

Vs 5.4 (sem árvore local, via AOSP): o android11-5.4 já tinha este mesmo
ION de ABI v2 — a reforma (heap query, alloc→fd, fim dos handles) é da era
4.19/5.4, e a transição ION→dma-buf heaps foi documentada pelo AOSP como
"5.4 kernel only", com `CONFIG_ION` desligado de vez no android12-5.10 em
2021-03-01. **Portar ION do 5.4 ACK não traz nada que a árvore local já não
tenha** — é o mesmo código, mesma ABI. O que os kernels MSM 5.4 de verdade
tinham a mais era a camada Qualcomm (heaps secure, ids legados, custom
ioctls) por cima, que nunca esteve na ACK.

## 3. Quais heaps o SDM439 realmente precisa

Boa notícia: poucos. O DTS do próprio aparelho
(`arch/arm64/boot/dts/qcom/msm8937-ion.dtsi` na fonte 4.9, idêntico no
`dts/samsung/msm8937-interposer-sdm439.dts:2622-2650`) define **só 4 heaps**,
nenhum carveout/chunk/system_contig:

| id legado | tipo 4.9 | região (msm8937.dtsi) | quem usa | equivalente 5.10 |
|---|---|---|---|---|
| 25 | SYSTEM | — (buddy/page pool) | gralloc, câmera, display, vídeo: praticamente tudo | `ION_SYSTEM_HEAP` ✔ existe (mas id vira 0) |
| 8 | SECURE_DMA (CP_MM) | `secure_mem`, shared-dma-pool reusável 112 MB, align 4 MB | conteúdo protegido (Widevine/DRM, câmera segura) | ✘ não existe; fingir com CMA comum quebra a garantia, não a alocação |
| 27 | DMA (QSEECOM) | `qseecom_mem`, 16 MB | QSEECOM/TrustZone (keymaster etc.) | CMA sobre a região ✔ alocação; falta o driver qseecom em si |
| 19 | DMA (QSEECOM_TA) | `qseecom_ta_mem`, 16 MB | idem, TA | idem |

Ou seja: **pra gráfico/câmera subirem, o heap que importa é um só, o
system** — e ele existe na árvore. Carveout, que o enunciado temia, o
SDM439 nem usa. Os outros três são (a) secure, que só importa pra DRM/CP —
sem ele, vídeo protegido cai pra L3/falha, o resto anda; e (b) qseecom,
que depende de portar o driver QSEECOM inteiro, problema maior que o heap.
Detalhe de DT: como o ION 5.10 não parseia DT, os heaps CMA nascem de
`cma_for_each_area()` (`ion_cma_heap.c:__ion_add_cma_heap`) — toda área CMA
declarada vira um heap DMA com nome = nome da área. Pra qseecom/secure
existirem como heaps separados, as regiões `secure_mem`/`qseecom_mem`/
`qseecom_ta_mem` do DTS novo precisam ser áreas CMA de verdade
(`linux,cma` / shared-dma-pool com `reusable`), e aí aparecem sozinhas —
mas com ids 1–8 na ordem de registro, não 8/19/27, e sem semântica secure.

## 4. O substituto que já vem ligado (quase)

`drivers/dma-buf/` tem o framework dma-buf heaps completo:
`dma-heap.c`, heaps `system` + `system-uncached`
(`heaps/system_heap.c:564-576`) e `cma` (`heaps/cma_heap.c`, um por área
CMA), UAPI `include/uapi/linux/dma-heap.h` com um único
`DMA_HEAP_IOCTL_ALLOC` por device `/dev/dma_heap/<nome>`. Falta só ligar
`CONFIG_DMABUF_HEAPS_SYSTEM=y` e `CONFIG_DMABUF_HEAPS_CMA=y` (o framework e
as libs já estão =y no gki_defconfig). Isso atende userspace novo
(libdmabufheap, minigbm, Mesa) e **não** atende blob que abre `/dev/ion`.

## 5. Caminhos, com esforço estimado

Estimativas em horas de trabalho focado (1 pessoa + IA, ritmo do plano),
**sem** contar o tempo de bring-up do resto do kernel — teste de verdade de
qualquer caminho só existe depois que o degrau "Android sobe" do plano
chegar perto. Nenhum caminho foi compilado/testado aqui.

### A. Só ligar `CONFIG_ION=y` + `ION_SYSTEM_HEAP=y` (+ `ION_CMA_HEAP=y`)

- **Esforço: ~0,5–2 h** (fragmento + conferir que compila junto do degrau 0;
  o código é mantido na ACK e está no android-recommended, risco de build
  baixo, mas não verificado — proibido compilar nesta pesquisa).
- **Entrega:** `/dev/ion` ABI v2 funcional, heap system (id 0) e heaps CMA.
- **Serve se** o userspace que aloca for ABI-v2-aware: libion nova que faz
  HEAP_QUERY e monta a máscara pelo id retornado. **Não serve** pra blob
  MSM legado (ioctl nem casa, §2). Qual dos dois é o caso do vendor atual
  do A01 é **não verificado** — decide-se com `strings`/strace no
  `libion.so`/gralloc do aparelho ou da ROM, coisa de minutos quando
  houver acesso; até lá, assumir o pior (legado), porque o vendor do
  SDM439 é da era Android 10/4.9.
- Vale fazer de qualquer jeito: é pré-requisito dos caminhos B e D e custa
  nada. Só não confundir "/dev/ion existe" com "blob aloca".

### B. Shim de ABI legada MSM sobre o ION da árvore (recomendado se for manter blob)

Patch localizado em `drivers/staging/android/ion/ion.c` (+ talvez
`ion_dma_buf.c`), sem portar driver nenhum:

1. Aceitar o ALLOC legado (struct 32 B / compat 32-bit) traduzindo pra
   alocação v2 e devolvendo handle fictício; tabela handle→dma_buf por
   arquivo aberto.
2. Traduzir máscara legada → heap real: bit 25→system, 27/19→heaps CMA
   qseecom (por nome), 8→CMA secure (sem garantia CP), demais bits
   conhecidos (21 system_contig, 24 SF, 22 ADSP…) → system como fallback.
   Ignorar/mapear flags CP_*/SECURE.
3. Emular FREE (solta handle), MAP/SHARE (devolve fd do dma-buf via
   `dma_buf_fd`/get_file), IMPORT (registra fd recebido como handle),
   SYNC e CUSTOM CLEAN/INV_CACHES via `dma_buf_begin/end_cpu_access`
   (ou no-op onde o heap system já faz manutenção — ponto a validar com
   câmera/display, é onde mora o risco de corrupção visual intermitente).

- **Esforço: ~8–24 h** de código (estimativa: 200–450 linhas), mais o
  tempo de depuração no aparelho, que é a parte imprevisível — cache sync
  errado não falha alto, falha como artefato na tela.
- **Entrega:** gralloc/câmera/display legados alocando do heap system real,
  com dma-buf de verdade por baixo (importável por DRM/freedreno depois).
  Secure continua fingido: alocação funciona, proteção não — Widevine
  provavelmente degrada, não trava o boot.
- É o caminho de melhor custo/benefício **se** a meta do degrau Android é
  subir o vendor velho. Não perde compliance que importe: o plano já é
  monolítico sem KMI.

### C. Portar ION do 5.4 ACK / portar `msm_ion` do 4.9

- **Do 5.4 ACK: esforço zero e ganho zero** — mesmo código/ABI do que já
  está na árvore (§2). Não fazer.
- **Do 4.9 MSM: ~2–6 semanas e beco sem saída.** O `msm_ion.c` depende da
  API cliente/handle que a reforma removeu, de `MSM_SECURE_BUFFER`/SCM pra
  secure, de parse DT próprio e de símbolos que não existem no 5.10.
  Seria reescrever o core antigo inteiro dentro do novo. O shim B entrega
  a mesma superfície de userspace por uma fração disso. Não fazer.

### D. Shim `/dev/ion` legado direto sobre dma-buf heaps (sem ION core)

Mesma frente legada do B, mas alocando via heaps dma-buf (`system`,
`system-uncached`, `cma-*`) em vez do core ION; nem liga `CONFIG_ION`.

- **Esforço: ~12–32 h** (300–600 linhas: device próprio, tabela de
  handles, tradução de máscara/flags, cache ops). Um pouco mais que o B
  porque reimplementa o que o core ION já faz (registro de heaps, shrinker,
  page pool, debugfs), um pouco mais limpo a longo prazo porque o futuro
  é dma-heap e some um subsistema staging.
- Faz sentido se o B esbarrar em atrito com o core v2, ou se a decisão for
  "ION nunca mais". Como primeiro passo, o B reaproveita mais.

### E. Trocar os HALs gráficos (drm_hwcomposer + minigbm + Mesa/freedreno)

- **Esforço: semanas a meses**, e é o degrau 3/5 do plano, não um atalho
  do ION: display via DRM/msm MDP5 + gralloc minigbm sobre dma-heap
  (`system`/`system-uncached`) elimina a dependência de `/dev/ion` **do
  gráfico**, mas câmera, vídeo (Venus), QSEECOM/keymaster e qualquer blob
  que abra `/dev/ion` continuam quebrados — câmera já está dada como
  morta no plano, então o custo marginal do ION nesse mundo é baixo.
- É o destino certo se o circo for até "tela utilizável"; não substitui
  B/D se a meta intermediária é `boot_completed` com vendor velho, porque
  aí quem aloca é o gralloc MSM.

## 6. Recomendação pro degrau Android do plano

1. No fragmento do degrau 0/1, já deixar prontos (sem custo):
   `CONFIG_ION=y`, `CONFIG_ION_SYSTEM_HEAP=y`, `CONFIG_ION_CMA_HEAP=y`,
   `CONFIG_DMABUF_HEAPS_SYSTEM=y`, `CONFIG_DMABUF_HEAPS_CMA=y`.
   ION e dma-heap coexistem sem conflito (devices e cores separados).
2. Antes de escrever shim, gastar os minutos de verificação no vendor
   atual: qual struct/máscara o gralloc/libion do A01 realmente usa
   (strace num processo que aloca, ou strings/símbolos no blob). Se por
   milagre for ABI v2 com heap query, o caminho A basta e o B morre.
3. Assumindo legado (provável): caminho **B**, mirando só heap system +
   tradução de máscara + FREE/MAP/SHARE/IMPORT/SYNC/CUSTOM-cache. Secure e
   qseecom como CMA fingido/sem garantia, documentado como tal.
4. No DTS novo, declarar `secure_mem`/`qseecom_mem`/`qseecom_ta_mem` como
   áreas CMA reusáveis nos tamanhos do 4.9 (112/16/16 MB) pra os heaps
   existirem com nome certo pros dois frameworks (ION CMA e dma-heap CMA
   enumeram as mesmas áreas).
5. SELinux: `/dev/ion` novo precisa de label/contexto no policy do vendor
   velho (que já tinha regra pro ion do 4.9 — conferir se o contexto casa
   com o misc device novo; no bring-up permissive do plano, não bloqueia).

## Fontes

- Árvore local ACK: `common-android13-5.10/drivers/staging/android/ion/`
  (Kconfig, ion.c, heaps/), `include/uapi/linux/ion.h`,
  `drivers/dma-buf/heaps/`, `arch/arm64/configs/gki_defconfig`,
  `kernel/configs/android-recommended.config:84`.
- Fonte 4.9 local do v13: `drivers/staging/android/ion/` (+ `msm/`),
  `include/uapi/linux/ion.h`, `include/uapi/linux/msm_ion.h`,
  `arch/arm64/boot/dts/qcom/msm8937-ion.dtsi`, `msm8937.dtsi` (regiões),
  `arch/arm64/boot/dts/samsung/msm8937-interposer-sdm439.dts:2622-2650`.
- AOSP, transição ION→dma-buf heaps e data do desligamento do CONFIG_ION
  no android12-5.10: https://source.android.com/docs/core/architecture/kernel/dma-buf-heaps
- Plano: `PLANO-510.md` (degrau 5, item 5 das dificuldades) e fragmentos
  `a01q-510.fragment` / `a01q-510-degrau0.fragment`.
