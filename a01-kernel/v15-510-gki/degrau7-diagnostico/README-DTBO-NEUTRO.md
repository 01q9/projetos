# DTBO neutro — 2º experimento do diagnóstico degrau 7 (preparado, NÃO flashado)

**Estado: só VM. Nada foi flashado, nada de SSH no aparelho, nenhum
artefato do degrau 7 foi alterado. Flashar ou não é decisão da Lizi,
quando ela quiser — este documento é o pacote pronto pra essa decisão.**

## O que é e por quê

O boot degrau 7 (flashado 2026-12-18) caiu em download mode. O
diagnóstico convergente apontou como causa nº 1 o ABL tentando aplicar
um overlay stock da partição `dtbo` sobre o DTB degrau 7: os overlays
stock têm 93 `__fixups__` para símbolos da base stock, o DTB degrau 7
não tem `__symbols__`, o `fdt_overlay_apply` falha com
`FDT_ERR_NOTFOUND` e apaga o magic da base — kernel/drivers/KernelSU
provavelmente nem rodaram. Esse risco já estava desenhado em
`../degrau3/DECISAO-DTBO-VBMETA.md`, que previa como 2º experimento
(exatamente este) um **dtbo neutro**: 9 overlays no-op com os mesmos
board-ids, sem fragmentos nem fixups, para o ABL aplicar "nada" com
sucesso e o kernel 5.10 subir com o DTB dele puro.

Variável isolada: o `boot.img` degrau 7 continua byte a byte o mesmo
(sha256 abaixo). A única coisa nova é esta imagem de `dtbo`.

## O que foi construído

`dtbo-neutro.img` — imagem dt_table no mesmo formato do dtbo stock
minerado (`../degrau1/staging/dtbo/dtbo.img`, doador SM-A015F):

- Header: magic `0xd7b7ab1e`, header_size 32, entry_size 32,
  entry_count 9, entries_offset 32, page_size 2048, version 0 —
  idênticos ao stock. `total_size=1652` (stock: 1.793.003).
- 9 entries, id/rev/custom todos zero (como no stock; a seleção é pelo
  `qcom,board-id` dentro de cada overlay), overlays contíguos a partir
  do offset 320 (como no stock), cada um com 148 B.
- Cada overlay neutro contém **só a raiz** com `model` e
  `qcom,board-id` copiados do overlay stock homólogo (lidos do binário
  FDT stock pelo gerador, não digitados): sem `fragment@*`, sem
  `__fixups__`, sem `__symbols__`, sem `__local_fixups__` (verificado
  por parse e por busca de strings no binário). Compilados com o dtc
  1.6.0 de `../out-degrau7/scripts/dtc/dtc`, sem `-@`.
- Arquivo preenchido com zeros até 8.388.608 B (tamanho do arquivo/
  partição do doador), para um eventual flash não deixar resto do
  conteúdo stock (trailer/AVB antigos) na partição. Padding verificado
  todo zero após o `total_size`.
- **Não** foram copiados o trailer Samsung `SignerVer02` nem o
  vbmeta/AVB stock embutido: a assinatura stock não valeria para
  conteúdo novo e copiá-la só fingiria validade (ver AVB abaixo).

| # | offset | size | model | qcom,board-id |
|---|---|---|---|---|
| 0 | 320 | 148 | SAMSUNG SDM439 QRD MP1 | `<0xb 0xf6>` |
| 1 | 468 | 148 | SAMSUNG SDM439 QRD EVB | `<0xb 0xf1>` |
| 2 | 616 | 148 | SAMSUNG SDM439 QRD DVT1 | `<0xb 0xf3>` |
| 3 | 764 | 148 | SAMSUNG SDM439 QRD MP3 | `<0xb 0xf8>` |
| 4 | 912 | 148 | SAMSUNG SDM439 QRD PVT | `<0xb 0xf5>` |
| 5 | 1060 | 148 | SAMSUNG SDM439 QRD EVT | `<0xb 0xf2>` |
| 6 | 1208 | 148 | SAMSUNG SDM439 QRD MP2 | `<0xb 0xf7>` |
| 7 | 1356 | 148 | SAMSUNG SDM439 QRD MP4 | `<0xb 0xf9>` |
| 8 | 1504 | 148 | SAMSUNG SDM439 QRD DVT2 | `<0xb 0xf4>` |

Qual board-id é a unidade da Lizi continua desconhecido — não importa
aqui: os 9 estão preservados, então qualquer um que o ABL selecionar é
no-op. (Se o ABL não selecionar nenhum, também serve.)

## Hashes (sha256) e tamanhos

| Arquivo | Tamanho | sha256 |
|---|---|---|
| `dtbo-neutro.img` | 8.388.608 | `8c929421551820f72ba67ead7b7d636b7e0399cbcdc3186bbe9c71474c8b7e76` |
| stock `degrau1/staging/dtbo/dtbo.img` (doador F) | 8.388.608 | `d01e60aedd5219881dd7263d434ba8119588f7c7d233eb9c3cdd7b13c9fc6591` |
| `degrau7/boot-a01q-v15-510-gki-degrau7.img` (intocado) | 67.108.864 | `ca9b5141f3c93b9bfa2eb4a1fb7d815db75d8ca8e49df1cfe6dfcd912be7ecba` |
| `degrau7/samsung-a01q-degrau7.dtb` | 25.829 | `1f5e94af2ca3b4613a2f74af9f04ed10ec2eeff6d8b916c8ea696aab9feb9af7` |
| `overlays-neutros/overlay-neutro-00.dtbo` | 148 | `b38176b2db6d121caa25959143fbf281f481772a2b88d183892a07b137f3c6a9` |
| `overlays-neutros/overlay-neutro-01.dtbo` | 148 | `6c8564c0829d93a2a9e7d645afc0137ef9db3dbead3995a983993bf330cdcd76` |
| `overlays-neutros/overlay-neutro-02.dtbo` | 148 | `0841b226090c13d27c1540038521aa6b109f5085a2ad9509e557193411ce387f` |
| `overlays-neutros/overlay-neutro-03.dtbo` | 148 | `edc173352cdfe623472a838a1ae5009efac765bd24d1b285b120480583f9c34e` |
| `overlays-neutros/overlay-neutro-04.dtbo` | 148 | `8dedfbd8f7f173468c806dbba216c10f8df35f4b2ef65509d8d945cedd80742b` |
| `overlays-neutros/overlay-neutro-05.dtbo` | 148 | `3a4bbd91e569feef13713ca7c1a9c4f7709dc6a986eadc72068e9537a5c03717` |
| `overlays-neutros/overlay-neutro-06.dtbo` | 148 | `5f71a483dac917ce2f20476f9d4c8ba8323f45caa969844e8b366dbd3e2b4dcb` |
| `overlays-neutros/overlay-neutro-07.dtbo` | 148 | `88835c26a28e1dee0e584ea35df1391ed4b97bad65d8ba4d89ac4c70f4bea848` |
| `overlays-neutros/overlay-neutro-08.dtbo` | 148 | `34eb581cec0c60f9ff0b2b40f5a5f49d6ab58ae030aa3b79f1feda31c76ef62f` |

## Verificação feita na VM

Simulação com o libfdt da árvore `common-android13-5.10`
(`scripts/dtc/libfdt/fdt_overlay.c`), via `simular-overlay.c`:
`fdt_open_into` da base num buffer maior + `fdt_overlay_apply`,
conferindo ret, magic da base e `fdt_check_header` depois.

| Combinação | Resultado |
|---|---|
| DTB degrau 7 + **cada um dos 9 neutros** | `ret=0`, magic `0xd00dfeed` **intacto**, model da base preservado ("Samsung Galaxy A01") |
| DTB degrau 7 + neutro-00 com folga **zero** (buffer = base+overlay exato) | `ret=0`, magic intacto |
| DTB degrau 7 + overlay **stock** (os 9, um a um) — controle | `ret=-1 (FDT_ERR_NOTFOUND)`, magic vira `0xffffffff` (**apagado**) — reproduz a falha diagnosticada |
| Base stock SDM439 (`dtb-stock-a01q-1.dtb`) + overlay stock-00 | `ret=0`, magic intacto (o par stock funciona, como esperado) |
| Base stock MSM8953 (`dtb-stock-a01q-0.dtb`) + overlay stock-00 | `ret=0`, magic intacto |
| Base stock SDM439 + neutro-00 | `ret=0`, magic intacto |

Ou seja: na simulação, o neutro remove exatamente a falha do overlay
stock sobre a base degrau 7, e nada mais muda.

### Como reverificar / regenerar

```sh
cd ~/workspace/a01-kernel-510-gki/degrau7-diagnostico
python3 gerar-dtbo-neutro.py        # regenera + re-parseia + imprime hashes
LIBFDT=../common-android13-5.10/scripts/dtc/libfdt
gcc -O2 -Wall -I$LIBFDT simular-overlay.c $LIBFDT/fdt.c $LIBFDT/fdt_ro.c \
  $LIBFDT/fdt_wip.c $LIBFDT/fdt_sw.c $LIBFDT/fdt_rw.c $LIBFDT/fdt_strerror.c \
  $LIBFDT/fdt_empty_tree.c $LIBFDT/fdt_addresses.c $LIBFDT/fdt_overlay.c \
  -o simular-overlay
./simular-overlay ../degrau7/samsung-a01q-degrau7.dtb overlays-neutros/overlay-neutro-00.dtbo
./simular-overlay ../degrau7/samsung-a01q-degrau7.dtb ../degrau1/staging/dtbo/overlays/overlay-00.dtbo
sha256sum dtbo-neutro.img
```

## AVB/vbmeta do dtbo — investigado, com desconhecido declarado

**Sim, o dtbo stock tem vbmeta próprio embutido na partição** (não é
igual ao boot, cujo doador tem `algorithm=NONE` e o repack recalcula o
digest). No arquivo doador minerado:

- Após o `total_size` (1.793.003) vem o trailer Samsung `SignerVer02`
  (512 B; build `A015FXXU5BVG2`, `SM-A015F_CIS_SER_QKEY0`), depois
  zeros, o blob vbmeta `AVB0` em 1.794.048 (2.112 B) e o footer `AVBf`
  nos últimos 64 B (`original_image_size=1.793.515` =
  total_size+trailer, `vbmeta_offset=1.794.048`, `vbmeta_size=2.112`).
- O vbmeta embutido é **assinado**: `algorithm_type=2`
  (SHA256_RSA4096; assinatura de 512 B, chave pública de 1.032 B
  embutida), `flags=0` (verificação não desabilitada nele),
  rollback_index 0, release string `avbtool 1.1.0`.
- Um único descritor: hash sha256 da partição `dtbo`,
  `image_size=1.793.515` — conferido na VM:
  `sha256(salt + imagem[:1.793.515])` bate com o digest gravado.

**O que não se sabe** (não está na VM): o conteúdo da partição
`vbmeta` do aparelho (não há `vbmeta.img` minerado aqui) — ou seja,
se ela tem chain descriptor pro dtbo e com que chave, nem se o ABL
desta unidade, com bootloader desbloqueado e boot customizado
aceito (v14 boota com AVB `NONE`), de fato **impõe** a verificação do
dtbo. Inferência razoável, não prova: se impusesse AVB estrito em
tudo, o boot v14/degrau7 com `algorithm=NONE` provavelmente nem
chegaria ao estágio de aplicar overlay. Mas dtbo pode ter caminho de
verificação próprio no ABL Samsung.

Consequências práticas:

- O `dtbo-neutro.img` **não tem** footer AVB nem vbmeta embutido
  (padding de zeros). Se o ABL impuser a verificação do dtbo, ele pode
  rejeitar antes de aplicar overlay — e aí um novo download mode
  **não** distingue "AVB rejeitou" de "outra causa": o teste ficaria
  inconclusivo quanto ao overlay (tempo logo→download e pstore
  ajudam a separar, ver roteiro).
- Uma variante com footer AVB `algorithm=NONE` + hash recalculado
  (espelhando o boot doador) é possível de construir, mas é **outra
  decisão/experimento** — não foi construída aqui, para não misturar
  variáveis nem fingir assinatura. Se o 2º experimento cair igual, ela
  é a candidata natural a 3º.
- O doador é SM-A015**F** e o aparelho é SM-A015**M**: equivalência
  F↔M do dtbo não está provada (já registrado no RELATORIO do
  degrau 1). Para o neutro isso pesa pouco (só model/board-id foram
  copiados, e os 9 board-ids cobrem a faixa), mas o **backup de volta
  tem que ser o dtbo da unidade dela**, não este doador.

## Riscos honestos

- `dtbo` é partição separada do `boot`: flashar mexe numa partição a
  mais, e voltar = reflashar o dtbo stock **da unidade dela** — que
  precisa estar salvo/backupado **antes** (leitura via TWRP/dd da
  partição, hash conferido, cópia fora do aparelho). Sem esse backup,
  não flashar.
- Com dtbo neutro + boot stock/v14 (kernel 4.9), o overlay de placa
  some: painel, touch, bateria/charging, SDHCI, teclas etc. vêm dele.
  Esperar tela/touch quebrados ou nem bootar direito nesse par. Ou
  seja: neutro só faz sentido junto do boot degrau 7, e a volta
  restaura **boot v14 + dtbo stock juntos**, sem bootar no meio com o
  par cruzado.
- AVB do dtbo trocado pode rejeitar (seção acima) — risco de
  inconclusão, não necessariamente de dano: download mode/TWRP
  continuam sendo a rota de volta, como já provado no 1º flash.
- Ausência do trailer Samsung `SignerVer02`: desconhecido se o ABL
  exige o trailer em dtbo customizado (no boot customizado ele não
  impediu). Outro motivo possível de rejeição inconclusiva.
- Tamanho da partição dtbo no SM-A015M dela não foi lido; o arquivo
  tem o tamanho do doador F (8 MiB). Se a partição dela for menor, o
  flash deve falhar no TWRP antes de gravar — conferir no backup
  (tamanho lido da partição) antes.
- Nada aqui prova que o kernel 5.10 boota: o neutro só remove o
  bloqueador nº 1 (overlay). Kernel/drivers podem parar no degrau
  seguinte — isso é o que o teste mede, com pstore como evidência.

## Roteiro mínimo de teste — QUANDO ela decidir

Pré-requisitos (os mesmos de sempre, sem exceção): backup TWRP novo
fora do SD formatado incluindo **dtbo + vbmeta + boot v14** (e leitura
do dtbo da unidade com hash), bateria >50% + carregador, hashes dos
arquivos conferidos no aparelho, pstore do estado atual coletado
antes, ordem explícita dela.

1. Numa sessão só de TWRP: flashar `dtbo-neutro.img` na partição
   `dtbo` **e** o boot degrau 7 (mesmo arquivo/hash de antes), sem
   rebootar entre os dois.
2. **Um boot só de evidência**, cronometrando: tempo do logo até
   download mode / tela / qualquer sinal, e o que aparece. Anotar.
3. Voltar ao TWRP e **coletar pstore antes de qualquer outro boot**
   (`/sys/fs/pstore`, `/data/misc/pstore`) — outro boot pode
   sobrescrever o console-ramoops.
4. Restaurar **boot v14 + dtbo stock (backup dela) juntos**, bootar e
   confirmar Android normal. Só então interpretar.
5. Leitura do resultado:
   - Passou do ponto anterior (logo mais longo, tela, log de kernel no
     pstore, Android): overlay era o bloqueador; próximo degrau é o
     que o log mostrar.
   - Download mode igual e imediato, pstore vazio: inconclusivo entre
     AVB/trailer rejeitando o dtbo e outra causa pré-kernel — próximo
     candidato é a variante AVB-NONE, como experimento separado.

## Arquivos nesta pasta

- `dtbo-neutro.img` — a imagem (não subir binário pro GitHub).
- `gerar-dtbo-neutro.py` — gerador + auto-verificação (fonte).
- `simular-overlay.c` — simulador libfdt (fonte; binário compilado
  `simular-overlay` é descartável/recompilável).
- `overlays-neutros/overlay-neutro-0{0..8}.dts/.dtbo` — fontes e
  overlays individuais.
- `README-DTBO-NEUTRO.md` — este arquivo.

Nada flashado. Decisão dela.
