# Degrau 6 fix1 — auditoria 2026-12-18 + trava pré-identidade

Retomada por ordem da Lizi 2026-12-18 2:02 AM -03
("cansei de esperar um pc pro degrau 6, continue, 30").
Descoberta: o coordenador anterior já tinha fechado
degrau 4, 3.5, 5 e 6 em 2026-12-16/17 (relatórios,
Images, boot.imgs, GitHub e issue #9), só o resultado
nunca chegou. Em vez de refazer, 6 helpers auditaram
read-only. **Nada flashado, aparelho intocado, sem SSH.**

## Auditoria (tudo confere, salvo ressalvas)

- 12/12 artefatos (Image/DTB/boot.img dos 4 degraus):
  sha256+tamanho idênticos aos relatórios. boot.img
  degrau 6: magic ANDROID!, header v2, page 2048,
  name msm8937, kernel gzip descomprime byte a byte
  igual à Image, DTB idêntico ao avulso, footer AVBf.
- Degrau 4: tetos FCC≤1,0A/ICL≤1,0A/FV≤4,40V no código,
  VBUS disabled, símbolos =y, sem bypass encontrado.
- Degrau 3.5: PHY/PLL/painel/LCDB/PWM ligados, símbolos
  =y, nós mdss/dsi/phy/painel/LCDB/backlight disabled
  (bias lab/ibb protegido), patch 5.594 linhas.
- Degrau 5: shim ION legado 770 linhas ligado, config
  Android =y, zero =m, símbolos no System.map.
- Degrau 6: KernelSU-Next v3.4.2 pin 4c706b59,
  KSU_VERSION 33355, CONFIG_KSU=y, SUSFS fora.
- GitHub 01q9/projetos: fonte/docs/fragmentos dos 4
  degraus presentes, tamanhos iguais aos locais;
  erros registrados na issue #9. Binários só na VM.
- Ressalva de log: nenhum log antigo contém "EXIT=0"
  literal (caudas limpas, 0 warning de compilador;
  merge-config tem warnings de override esperados).

## Fix aplicado (achado da auditoria)

Pré-identidade era só default, não trava: userspace
podia escrever FCC até 1,0A e FV até 4,40V no psy
`battery` antes da identidade da unidade. Corrigido
em `qcom_pmi632_charger.c`: novos tetos de perfil
`fcc_cap_ua`/`fv_cap_uv`, inicializados em
500 mA/4,20 V, só sobem pelo perfil DT
(monitored-battery) e nunca acima dos tetos duros
1,0A/4,40V. Clamps e propriedades *_MAX usam o teto
de perfil. Com o DTS atual (500 mA/4,20 V), nenhum
caminho — DT, APSD, userspace — passa disso em
FCC/FV. ICL segue ≤1,0A (DCP/CDP), como planejado.

## Build fix1

clang/LLD 14.0.6, incremental sobre out-degrau6, -j2,
`make Image qcom/samsung-a01q.dtb`:
**EXIT=0 literal** em `build-image-degrau6-fix1.log`,
0 warnings, charger recompilado.

| artefato | tamanho | sha256 |
|---|---|---|
| Image-5.10.276-a01q-degrau6-fix1 | 31.074.816 B | `857091c4577014d95a088d3247b2a7c4ce1a5f4c308fae85d789781c09cf8907` |
| boot-a01q-v15-510-gki-degrau6-fix1.img (header v2, 64 MiB, DTB degrau6 conferido byte a byte) | 67.108.864 B | `f068eaf7a6daac0ccb8984119c999bb4b834fd8d79903cd232f3a5e08ea8174c` |

Artefatos originais do degrau 6 preservados sem
alteração. Binários na VM; fonte do charger corrigido
+ este relatório sobem pro GitHub.

## Não verificado / portões

Compilar ≠ bootar: kernel 5.10 nunca bootou. Falta,
nesta ordem: backup TWRP novo fora do SD formatado,
identidade da unidade no 4.9 (painel/touch/bateria,
roteiro em degrau4/ROTEIRO-IDENTIDADE-4.9.md),
canário pstore (degrau3/CANARIO-PSTORE-V14.md),
bateria >50% + carregador + medidor USB, e ordem
explícita da Lizi pro flash em si. Manager par do
degrau 6 é v3.4.2; rollback 4.9 exige manager v3.2.0.
