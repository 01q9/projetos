# a01-kernel-510-gki

Port por diversão de kernel 5.10 (base ACK android13-5.10, monolítico,
sem KMI/GKI estrito) pro Samsung Galaxy A01 SM-A015M (a01q, SDM439).

- `PLANO-510.md` — viabilidade honesta, síntese de 20 helpers, plano em degraus.
- `a01q-510.fragment` — fragmento de config inicial proposto (não testado).
- Árvore clonada localmente na VM em `common-android13-5.10/`
  (android13-5.10-lts @ 3a8c2a13, 5.10.276) — não versionada aqui.

Estado: degrau 0. Clone + inspeção feitos; `gki_defconfig` falhou por
falta de flex na VM (erro exato no PLANO). Nada compilado, nada
flashado, aparelho intocado. Flash só com backup TWRP novo e ordem
explícita. Rollback: boot v13/v14 das releases.
