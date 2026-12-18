# DTBO neutro AVB-NONE — candidato construído na VM (NÃO flashado)

Contexto: o `dtbo-neutro.img` sem footer AVB foi flashado (com o
v14-oc) e o ABL rejeitou → download mode, sem backup do dtbo stock da
unidade. Esta variante adiciona **só** a estrutura AVB que faltava, sem
mudar um byte do corpo dt_table. Flashar ou não, e com qual boot, é
decisão da Lizi/coordenação — nada foi flashado nem houve SSH.

## Arquivo

| Arquivo | Tamanho | sha256 |
|---|---|---|
| `dtbo-neutro-avbnone.img` | 8.388.608 | `0f3ebfb1194681b4c224f865679ebd002cb5190976d6b0ab92caea8ece5a6bfc` |
| `dtbo-neutro.img` (intocado) | 8.388.608 | `8c929421551820f72ba67ead7b7d636b7e0399cbcdc3186bbe9c71474c8b7e76` |

Gerador reproduzível: `gerar-dtbo-neutro-avbnone.py` (Python puro;
**não há avbtool na VM** — nem no PATH, nem módulo Python, nem nas
árvores; os repack v13/v14 já construíam AVB assim).

## Evidência byte a byte (parse na VM)

**Dtbo stock doador** (`../degrau1/staging/dtbo/dtbo.img`, SM-A015F,
8.388.608 B): dt_table `total_size=1.793.003` → trailer Samsung
`SignerVer02` de 512 B (build `A015FXXU5BVG2`,
`SM-A015F_CIS_SER_QKEY0`) → zeros → vbmeta `AVB0` em **1.794.048**
(= align4096 de 1.793.515), 2.112 B → zeros → footer `AVBf` nos
últimos 64 B (`original_image_size=1.793.515` = total+trailer,
`vbmeta_offset=1.794.048`, `vbmeta_size=2.112`). Vbmeta **assinado**:
`algorithm=2` (SHA256_RSA4096), `auth_size=576` (hash 32 + assinatura
512), `aux_size=1.280`, pubkey 1.032 B em aux+200, `flags=0`,
rollback 0, release `avbtool 1.1.0`. **Um único descritor, tag 2
(hash)** — não hashtree: `partition=dtbo`, `image_size=1.793.515`
(inclui o trailer no hash), sha256, salt/digest 32 B;
`sha256(salt+img[:1.793.515])` confere com o digest gravado.
`add_hashtree_footer` é a ferramenta errada aqui (hashtree é pra
partição com dm-verity; dtbo usa hash descriptor, como o boot).

**Boot v14-oc aceito/bootando nesta unidade** (a forma provada):
footer `AVBf` 1.0, vbmeta 704 B em `vbmeta_offset=original_image_size`
(15.771.648), `algorithm=0` (**NONE**), `auth_size=0`, `flags=0`,
rollback 0, release `avbtool 1.3.0`, hash descriptor tag 2
`partition=boot` sha256 salt/digest 32 B conferindo, + 2 property
descriptors (fingerprint/os_version do doador), **sem trailer
SignerVer02** em lugar nenhum. Ou seja: este ABL, desbloqueado, já
aceita vbmeta NONE sem assinatura e sem trailer Samsung — no boot.

**Neutro rejeitado**: corpo dt_table 1.652 B + zeros; últimos 64 B são
zeros, **sem magic `AVBf`**. Hipótese que melhor explica os três
fatos: sem footer, o ABL/libavb nem carrega o vbmeta do dtbo (erro de
formato/IO, que o desbloqueio não perdoa); com footer+NONE+hash
correto, é no máximo erro de verificação de assinatura, que o
desbloqueio perdoa — exatamente o que acontece com o boot.

## O que o candidato é

Espelho da forma aceita do boot, com a geometria do dtbo stock:

- `[0:1652]` corpo dt_table **byte-idêntico** ao neutro (9 overlays
  no-op, mesmos board-ids); sha256 do corpo
  `ac87eaa80e8f9b4e2d71d795b4b0d61712b63fd55684ece8008648010a0da6d0`.
- `[1652:4096]` zeros; vbmeta em **4096** (align4096 do original,
  como no stock), 512 B: header 256 B com todos os campos iguais aos
  do boot aceito (algorithm NONE, auth 0, flags **0**, rollback 0,
  release `avbtool 1.3.0`), exceto tamanhos/offsets do aux
  (`aux_size=256`, `desc_size=200`, `pubkey_off=200` — sem as property
  descriptors do boot, que são do doador e não fazem sentido em dtbo).
- Um hash descriptor tag 2: `partition=dtbo`, `image_size=1652`,
  sha256, salt = `sha256(corpo)` (determinístico, como o repack),
  digest = `sha256(salt+corpo)` =
  `04982a413dea90ec7e3b9876de6a83dadd7afa4a248cc86d4effc743d19bf918`,
  conferido por re-parse independente.
- Aux preenchido até múltiplo de 64 (200→256), como stock (1232→1280)
  e boot (416→448). Footer `AVBf` 1.0 nos últimos 64 B:
  `original_image_size=1652`, `vbmeta_offset=4096`, `vbmeta_size=512`.
  Resto zeros. Total exato 8.388.608 B. Diff contra o neutro: só
  vbmeta + footer.

Equivalente avbtool (se existisse na VM):
`avbtool add_hash_footer --partition_name dtbo --partition_size 8388608
--hash_algorithm sha256 --algorithm NONE` sobre o corpo de 1.652 B
(salt aleatório lá; aqui determinístico).

**flags=0, não 3, de propósito**: flags de vbmeta (bit0 verity off,
bit1 verification off) só são honradas pelo libavb no vbmeta de topo
(partição `vbmeta`), não no vbmeta embutido via footer de uma
partição; o boot provado nesta unidade tem flags=0 e o default do
`add_hash_footer` é 0. Mudar pra 3 desviaria da forma provada sem
mecanismo conhecido de ajuda. Se este candidato cair igual, flags=3 é
um botão seguinte possível — mas a evidência aponta o footer ausente
como o problema, não flags.

## Incertezas declaradas (aceitação pelo ABL Samsung)

1. **Conteúdo da partição `vbmeta` da unidade é desconhecido** (não há
   `vbmeta.img` na VM): se ela tem chain descriptor pro dtbo com chave
   Samsung, o vbmeta NONE falha a assinatura — e só boota se o ABL
   desbloqueado perdoar verificação também no caminho do dtbo, como
   perdoa no boot. Se o caminho do dtbo for estrito mesmo desbloqueado,
   nenhum vbmeta sem a chave Samsung passa, e a saída é dtbo stock
   assinado (o doador F existe na VM em `../degrau1/staging/dtbo/`,
   mas equivalência F↔M não está provada).
2. **Trailer `SignerVer02` ausente**: o boot customizado prova que ele
   não é exigido no boot; no dtbo é desconhecido. Não foi forjado
   trailer falso (strings do doador F seriam modelo/build errados).
   Se o ABL exigir presença do trailer no dtbo, este candidato cai
   igual ao neutro — próximo botão seria bloco de 512 B incluído em
   `original_image_size`/hash.
3. `original_image_size=1652` (só o dt_table) vs stock que inclui
   trailer; e `vbmeta_offset` alinhado a 4096 como o stock (o boot
   aceito nem é alinhado a 4096, então alinhamento não parece
   exigência deste ABL).
4. Tamanho da partição dtbo da unidade M não foi lido; 8 MiB é o do
   doador F (o neutro de 8 MiB já foi flashado, o que sugere que
   coube — confirmar com quem flashou).

## Aviso de pareamento (importante)

Este candidato resolve **só a rejeição AVB**. Os overlays continuam
no-op: pareado com boot v14-oc (kernel 4.9), falta o overlay de placa
stock — painel/touch/charging/SDHCI vêm dele, então esperar tela/
touch quebrados ou boot incompleto nesse par. Ele faz sentido como
par do boot degrau 7 (DTB próprio) ou como degrau de diagnóstico
(ABL aceita o dtbo?); **não restaura** o dtbo stock nem a função
completa com o v14. Recuperação de função = dtbo stock assinado.
