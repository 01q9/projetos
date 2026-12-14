# Tentativa build low-memory LineageOS 23.2 a01q na VM — 2026-12-14

Pedido da Lizi: tentar mesmo racionando RAM. Nada flashado, nada testado.

## Medido nesta VM
- 4 vCPU, 7.8 GiB RAM, ~0.5-0.7 GiB available, 1 GiB swap existente.
- `swapon` de swapfile: **Operation not permitted** (testado 1G, removido).
  Sem /dev/zram. Ou seja: nao ha como criar os 32-40GB de swap que o
  build low-memory precisaria. Teto duro = 7.8GB + 1GB.
- Disco: 140GB livres antes do sync.
- Nao existe branch lineage-23.3 no LineageOS/android (ls-remote:
  23.0, 23.1, 23.2). Alvo = 23.2.

## O que foi feito
- repo init lineage-23.2 --depth=1 em build-attempt/src (993 projetos).
- local_manifest a01q.xml: corrigido conflito remote "github" ->
  "a01q-github" (sync abortava com "remote github already exists").
- repo sync -c --no-tags --optimized-fetch --force-sync -j8 rodando em
  background (log build-attempt/sync.log). -j2 media ~130MB/min;
  -j8 ~10MB/s no inicio. Fetch nao e o gargalo de RAM.
- build-attempt/build-lowmem.sh: ccache off, GOMEMLIMIT=6GiB, GOGC=50,
  WITH_DEXPREOPT=false, m bacon -j2.

## Bloqueios honestos (ordem)
1. RAM: analise do Soong ~30GB commit (Android 14, tende pior no 16),
   independente de -j. Sem swap criavel, OOM quase certo nessa fase.
   Wiki Lineage pede 64GB RAM / 400GB disco p/ lineage-21+.
   Relatos de sucesso low-RAM param em 16GB+swap; nenhum em 8GB p/ A14+.
2. Disco: sync depth=1 + out/ de um device provavelmente estoura os
   140GB (estimativa total 164-272GB). ccache off obrigatorio.
3. Porte: FCM target-level=5, HALs HIDL, eBPF 5.4 no kernel 4.9,
   backports nao aplicados. Mesmo buildando, boot nao garantido.

## Veredito
Sync vale como preparo (arvore reaproveitavel se VM expandir), mas ROM
completa nesta VM e improvavel por RAM sem swap + disco. VPS 32-64GB
por horas continua o caminho realista.
