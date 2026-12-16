# Release degrau 0 do kernel 5.10 pro A01 — RASCUNHO (não criado)

Preparado em 2026-12-15, somente leitura no GitHub + escrita deste arquivo.
**Nenhuma release foi criada, nenhum asset foi subido, nada foi deletado.**
Regra sagrada mantida: kernels/releases do GitHub nunca são deletados.

## Estado verificado no GitHub (GET, 2026-12-15)

- Repo `01q9/projetos`: privado, branch padrão `main`, último push
  2026-12-15T23:27:36Z, 8 issues abertas.
- Tag/release `a01-kernel-v15-510-gki-degrau0`: **não existe** (404 nos dois:
  `GET /repos/01q9/projetos/releases/tags/a01-kernel-v15-510-gki-degrau0` e
  `GET /repos/01q9/projetos/git/ref/tags/a01-kernel-v15-510-gki-degrau0`).
  Nenhuma das 22 releases listadas é do 5.10/degrau 0 — caminho livre, sem
  colisão de tag.
- Pasta `a01-kernel/v15-510-gki/` no GitHub tem só 3 arquivos:
  `PLANO-510.md`, `README.md`, `a01q-510.fragment`. Os arquivos locais
  `REPACK-510.md`, `repack-510.py` e `a01q-510-degrau0.fragment` ainda
  **não** estão no GitHub (subir fonte é passo separado, com ordem da Lizi;
  não foi feito nesta preparação).

## Formato casado com as releases recentes de kernel

Molde: `a01-kernel-v14-oc` ("A01 kernel v14-oc (v13 + overclock) — NÃO
TESTADO", prerelease, target `main`, assets `boot-*.img` de 67.108.864 B +
zip TWRP). Estrutura das notas dela: título `#`, aparelho/ROM/base,
`**NÃO TESTADO em aparelho. Nada flashado.**`, mudança, build/verificação,
`## Deliverables` com tamanho + SHA-256 por asset, `## Manager`,
`## Teste e riscos — ler antes de flashar` com bateria/backup/rollback.
O rascunho abaixo segue essa estrutura. A v13 é a única release de kernel
não-prerelease (testada em aparelho real); degrau 0 é prerelease, como
v14 e todas as anteriores não testadas.

Observação fora do escopo: as notas da v14-oc ainda dizem "NÃO TESTADO",
embora ela tenha bootado no aparelho em 2026-12-14. Atualizar nota é
edição (PATCH), não deleção, mas não foi feito aqui.

## Metadados propostos da release

- Tag: `a01-kernel-v15-510-gki-degrau0`
- Título: `A01 kernel v15-510-gki degrau 0 (5.10.276 genérico) — NÃO TESTADO, esperado não bootar`
- `target_commitish`: `main`
- `prerelease`: `true`
- `draft`: `true` na criação (publicar só depois de assets conferidos e
  com ordem da Lizi)
- Assets propostos: `boot-a01q-v15-510-gki-degrau0.img` e
  `Image-a01q-v15-510-gki-degrau0` (ajustar sufixo `.gz` se o asset for a
  Image.gz em vez da Image crua; registrar os dois hashes nas notas)

Payload de criação (JSON via arquivo, quando autorizado — NÃO executado):

```json
{
  "tag_name": "a01-kernel-v15-510-gki-degrau0",
  "target_commitish": "main",
  "name": "A01 kernel v15-510-gki degrau 0 (5.10.276 genérico) — NÃO TESTADO, esperado não bootar",
  "body": "<texto da seção abaixo, placeholders preenchidos>",
  "draft": true,
  "prerelease": true
}
```

Comando futuro (o helper atual suporta esta parte, é JSON em api.github.com):

```text
python3 ~/workspace/custom-connectors/custom.github/bin/github_api.py post-json /repos/01q9/projetos/releases <arquivo.json>
```

## Texto da prerelease (pronto pra preencher os <placeholders>)

```markdown
# A01 kernel v15-510-gki degrau 0 — 5.10.276 genérico, marco falso

Samsung Galaxy A01 SM-A015M (a01q), LineageOS 22 / Android 15.
Base: ACK `android13-5.10-lts` @ `3a8c2a13132345bd4635d207f13e53524d4f1cb1`
(5.10.276), monolítico pragmático, sem KMI/GKI estrito. Plano completo em
`a01-kernel/v15-510-gki/PLANO-510.md`.
**NÃO TESTADO em aparelho. Nada flashado. ESPERADO NÃO BOOTAR.**

## O que é (e o que não é)

Degrau 0 é só toolchain + compilação: `gki_defconfig` +
`a01q-510-degrau0.fragment` (LTO/CFI/debug/sanitizers off pra caber na VM),
Image genérica arm64. **Zero cola de SoC**: esta árvore não tem suporte
msm8937/sdm439 (sem GCC/pinctrl/DTS do SDM439 — conferido por grep), então
o DTB/DTBO stock herdado no repack tem bindings downstream do 4.9 que não
casam com o 5.10. Sem clocks/regulators descritos, o kernel morre cedo:
logo da Samsung (é do bootloader, não prova kernel vivo), queda pro
fastboot ou watchdog estacionando em ~12 s — sintoma igual ao loop v7–v10.
Compilar é o marco falso: prova o ciclo de build, não prova boot.
Sem KernelSU neste degrau (entra só com kernel bootando, degrau 6 do plano).

## Build/verificação (VM)

- Compilador: <clang/versão ou GCC fallback — preencher com o que foi usado>
- Comando: <comando exato de config + build>
- Image: <tamanho> B; Image.gz embutida no boot.img: <tamanho> B
- Repack: `repack-510.py`, método v13/v14 (header v2 herdado do doador v14,
  ramdisk/DTB/cmdline stock, id SHA1 e footer AVB recalculados, 64 MiB).
- Verificações feitas: <py_compile/dry-run/auto-verificação do repack/etc.>
- NÃO verificado: boot, tela, touch, WiFi, charging, USB — nada em aparelho.

## Deliverables

- boot-a01q-v15-510-gki-degrau0.img — <tamanho> B (esperado 67.108.864 B;
  conferir o real antes de publicar)
  SHA-256 <sha256 do boot.img>
- Image-a01q-v15-510-gki-degrau0 — <tamanho> B
  SHA-256 <sha256 da Image>
- Image.gz embutida (se diferente do asset acima) — <tamanho> B
  SHA-256 <sha256 da Image.gz>

## Manager

Este kernel não tem KernelSU: não há manager pra ele. O manager
KernelSU-Next **v3.2.0 continua sendo o par dos kernels 4.9** (v13/v14,
driver 33129). **Não aceitar upgrade v3.4.2** por causa desta release —
quebra o pareamento com o 4.9. Não patchar com Magisk.

## Teste e riscos — ler antes de flashar

- **FLASH PROIBIDO** sem as três condições juntas: (1) backup TWRP novo
  guardado **fora do SD formatado em 2026-12-14** (o backup antigo foi
  perdido naquele format; o plano de resgate no papel está desatualizado
  até existir backup novo), (2) bateria >50% com carregador plugado,
  (3) ordem explícita da Lizi. Sem isso, esta release é só artefato de
  registro do degrau 0.
- Esperado não bootar (ver acima). Se um dia for flashado como teste de
  isolamento, marco real de kernel vivo é pstore/ramoops ou USB
  enumerando — logo da Samsung não conta.
- Rollback: Volume− + Power 10 s, rcvr3 (TWRP), restore **só Boot** do
  v13/v14 (img nas releases `a01-kernel-v13-clean-ksu-modern` /
  `a01-kernel-v14-oc` e na VM; v14 também em `/sdcard/kernels` no
  aparelho). Nunca sobrescrever o backup bom com backup deste kernel.
```

## Caminho de upload de asset — o que o helper atual NÃO suporta

Lido o código de
`~/workspace/custom-connectors/custom.github/bin/github_api.py` (inteiro,
~35 linhas). Criar a release em si ele suporta (`post-json` pra
`api.github.com`), mas **subir asset de release, não**. Faltam três coisas,
todas estruturais:

1. **Host não registrado.** A URL base é hardcoded
   `https://api.github.com` + path, e a credencial é anexada com
   `allowed_hosts=["api.github.com", "github.com"]`. Upload de asset da
   API do GitHub é outro host:
   `POST https://uploads.github.com/repos/01q9/projetos/releases/{release_id}/assets?name={nome}`
   (é o `upload_url` que a criação da release devolve). Sem
   `uploads.github.com` registrado como host da conexão `custom.github`,
   a credencial não vai pra lá — e registrar host novo é mudança de
   escopo da credencial, que precisa passar pelo fluxo seguro de conexão
   com aprovação da Lizi. Não contornar: nada de token em chat/arquivo/
   variável de ambiente, nada de reaproveitar a credencial fora do host
   registrado.
2. **Corpo binário não existe no helper.** Todo payload passa por
   `json.dumps(...)` com `Content-Type: application/json`. Asset é corpo
   binário cru (os bytes do arquivo), com `Content-Type:
   application/octet-stream` (ou o tipo do arquivo) e o nome no query
   param `?name=`. Precisa de um subcomando novo, ex.:
   `upload-asset <release_id> <arquivo> [nome-no-asset]`, que lê o arquivo
   em bytes e faz o POST pro `uploads.github.com`.
3. **Timeout de 60 s** (`urlopen(..., timeout=60)`): apertado pra um
   boot.img de 64 MiB dependendo da banda da VM. O subcomando novo deve
   usar timeout maior pro upload.

O que NÃO é alternativa: subir o binário como arquivo do repo via
Contents API (`PUT /repos/.../contents/...`, base64) — isso é arquivo em
git, não asset de release; incha o histórico pra sempre, esbarra em
limite de tamanho da API e viola a regra de fonte-só no repo. As releases
antigas têm assets, então algum caminho já foi usado antes, mas não é
este helper no estado atual — não presumir qual foi.

Sequência futura, quando a Lizi autorizar criar a release de verdade:

1. Preencher placeholders (tamanhos + SHA-256 reais da Image/Image.gz/
   boot.img, compilador e comando exatos) e reler os avisos.
2. `post-json /repos/01q9/projetos/releases` com `draft: true`,
   `prerelease: true` (payload acima) → guardar `id` e `upload_url` da
   resposta.
3. Subir os assets pelo caminho novo (item 1+2 acima resolvidos antes).
4. Conferir com GET (`/repos/01q9/projetos/releases/{id}/assets`): nomes
   e tamanhos batendo com os locais; hash local já registrado nas notas.
5. Só então publicar (`patch-json` com `{"draft": false}`), com ordem da
   Lizi. Flash continua proibido pelas condições das notas, independente
   da release existir.

## Checklist antes de criar de verdade

- [ ] Image 5.10 compilada de verdade e boot.img repackado (hoje: nada
      compilado — `gki_defconfig` ainda nem rodou, falta flex/bison/bc).
- [ ] Placeholders de tamanho/SHA-256 preenchidos com valores medidos.
- [ ] Fonte do degrau 0 no GitHub (`REPACK-510.md`, `repack-510.py`,
      `a01q-510-degrau0.fragment`) ou decisão explícita de não subir ainda.
- [ ] `uploads.github.com` registrado na conexão + subcomando de upload
      binário no helper (com aprovação da Lizi pro host novo).
- [ ] Ordem explícita da Lizi pra criar/publicar a prerelease.
