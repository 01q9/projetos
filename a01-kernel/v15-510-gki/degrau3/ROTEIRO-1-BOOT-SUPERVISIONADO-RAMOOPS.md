# Degrau 3 — roteiro do 1º boot supervisionado do kernel 5.10 lendo ramoops

Preparado em 2026-12-15/16, frente de roteiro do degrau 3.
**Nada aqui foi executado: sem SSH, sem flash, aparelho intocado.**
Este arquivo é o passo a passo pra um dia executar com a Lizi presente
e ordem explícita dela. Ele consolida `degrau2/RELATORIO-DEGRAU2.md`,
`degrau2/staging/03-pstore-leitor.md` (leitor/canário),
`degrau2/staging/20-reboot.md` (resgate), `degrau2/staging/23-evidencia.md`
(sinais físicos — **não** integrados no degrau 2, ver §2) e
`degrau2/staging/27-dtbo.md` (proveniência/board-id).

## 1. O que este teste é (e o que não é)

- **Objeto:** um único boot do artefato do degrau 2,
  `boot-a01q-v15-510-gki-degrau2.img` (67.108.864 B, sha256
  `c959b672b37851bdb787d9a0b953dd81ada963274d8ed5873528a1fdfa452efc`;
  Image `584c09341526dea046a7385becef4e7ee9c22cfacc8ccb6da67e5506aa228bd8`,
  DTB `29a222afd950be714dae86834fa4708c540a2a493178806db5425f81722cd2bd`),
  header v2, ramdisk/cmdline do v14, DTB novo, AVB recalculado.
- **Meta:** evidência, não uso. O sucesso é voltar com o
  `console-ramoops-0` do boot 5.10 lido no v14 — mesmo que o log
  termine em panic. Android subindo seria surpresa, não o critério.
- **Esperado:** logo da Samsung (é do bootloader, não prova kernel
  vivo), possivelmente tela preta/logo parado, queda em fastboot em
  ~13 s se o watchdog morder sem pet, ou hang (o degrau 2 tem
  `CONFIG_PANIC_TIMEOUT=0`: panic **não** reboota sozinho, fica
  parado esperando force-off — isso é de propósito, protege o log).
- **Um boot só.** Nada de bootar o 5.10 de novo "pra confirmar" antes
  de ler o ramoops: cada boot novo sobrescreve o console circular e o
  record único de 256 KiB do boot que interessa. Um teste por sessão,
  log lido antes de qualquer mudança seguinte.
- **Só a partição `boot` muda.** `dtbo`/`vbmeta`/`prism`/`optics`/
  `recovery` ficam stock/intocados neste primeiro teste (decisão em
  §3.4). Rollback é restore/flash **só do Boot** v14 (ou v13).
  Nunca Magisk nos kernels do A01. Nunca restore de `data` pra
  problema de kernel.

## 2. Como a evidência volta (resumo do desenho já provado na VM)

- O escritor 5.10 usa a região **stock** do DTBO:
  `ramoops@9fb00000` + 1 MiB, record/console/ftrace/pmsg de 256 KiB
  cada, sem ECC. O nó está no DTB novo do degrau 2.
- O leitor é o **próprio v14 (4.9) bootando Android normal**: o
  overlay stock declara o mesmo nó e o config do v13/v14 tem
  `PSTORE/PSTORE_CONSOLE/PSTORE_PMSG/PSTORE_RAM=y` (conferido na VM).
  Sem kernel leitor remendado, sem cmdline especial.
- Canal principal: `console-ramoops-0` (texto cru, legível na hora).
  O record `dmesg-ramoops-0` deve vir como **`dmesg-ramoops-0.enc.z`**
  (deflate cru do 5.10 × zlib esperado pelo leitor 4.9) — é esperado,
  não é erro: copia do jeito que está e decodifica offline na VM.
  `ftrace-ramoops` é resíduo stock, ignorar. `/proc/last_kmsg` é do
  sec_debug do 4.9 — **não** é evidência do 5.10, não confundir.
- Sem beacon neste boot: vibrator/torch da frente 23 **não** entraram
  no degrau 2. Vibração que houver é do ABL/Samsung (linha de base em
  §3.5). As evidências são: sintoma + tempo até cair, ramoops e, se
  chegar longe, USB enumerando (adb só nasce no second-stage init —
  evidência tardia).

## 3. Pré-requisitos — todos, nesta ordem, antes do dia do flash

Sem qualquer item abaixo fechado, **não flasha**. Cada item tem seu
critério de parada (§7 resume).

### 3.1 Ordem explícita da Lizi

Ordem nomeando o teste ("pode flashar o boot do degrau 2 do 5.10 e
bootar uma vez"), com ela presente/supervisionando a sessão inteira
(flash → observação → leitura → rollback confirmado). Autorização
genérica de "degrau 3" ou de pesquisa **não** cobre o flash. Sessão
com tempo folgado, sem pressa, roteiro aberto fora do A01
(iPhone/PC/papel) — durante a leitura não é hora de procurar instrução.

### 3.2 Backup TWRP novo, fora do SD formatado, conferido

O backup antigo (prism/boot/recovery/data) foi perdido em 2026-12-14
quando aquele SD virou mídia Fedora; o plano de resgate de papel está
stale até existir backup novo.

1. Bateria **>50%** e carregador plugado pra fazer o backup também.
2. No TWRP (rcvr3: Volume+ + Power, soltar o Power no logo, manter
   Volume+), Backup de **prism/boot/recovery/data** (o conjunto do
   plano dela; no mínimo Boot, mas o combinado é o conjunto).
3. **Confirmar em voz alta o destino antes de começar**: memória
   interna ou outro cartão — nunca o SD formatado/Fedora, e conferir
   qual armazenamento o TWRP selecionou (Select Storage) antes do
   swipe. Espaço livre conferido antes.
4. Depois: conferir que o backup aparece na lista de Restore com
   data/tamanho plausíveis e **copiar pra fora daquele lugar**
   (PC/iCloud/GitHub privado conforme o costume dela — backup que só
   existe num lugar só é meio backup). Anotar onde ficou.
5. Parar se: backup falhar, não aparecer no Restore, destino incerto
   ou espaço insuficiente. Sem backup novo conferido, flash proibido
   — sem exceção, mesmo com ordem.

### 3.3 Canário pstore no v14 (sem flash nenhum)

Prova na unidade dela que o canal de leitura funciona **antes** de
valer alguma coisa. Roteiro completo em
`degrau2/staging/03-pstore-leitor.md`; resumo executável, com bateria
>50% e carregador, tudo leitura exceto marcador em `/dev/pmsg0` e
`/dev/kmsg` (root, inofensivo). **Não provocar panic/oops** pra testar.

1. Inventário no Android v14 (Termux `su` ou adb): `uname -a`;
   `zcat /proc/config.gz | grep -E 'PSTORE|PANIC_TIMEOUT'`;
   `dmesg | grep -i ramoops` (esperado: attach de `0x100000@0x9fb00000`,
   ecc 0/0); `ls -la /sys/fs/pstore/`; `mount | grep pstore`;
   `ls /proc/device-tree/reserved-memory/ | grep -i ramoops`.
   **Parar se** não houver attach/nó: o DTBO da unidade (SM-A015M)
   difere do minerado (SM-A015F) e o desenho volta pro coordenador.
2. Marcador + reboot **normal** (pela interface, não force-off):
   `echo "CANARIO-510-$(date +%s)" > /dev/pmsg0` e o mesmo marcador
   em `/dev/kmsg`. No boot seguinte, primeira coisa:
   `grep -a CANARIO-510 /sys/fs/pstore/pmsg-ramoops-0
   /sys/fs/pstore/console-ramoops-0`. Marcador nos dois = canal
   Android→Android provado. Ausente = investigar (ROM apagando?
   região zerada no reset?) antes de confiar.
3. Cruzamento com TWRP: marcador de novo no Android, reboot pro
   rcvr3, e no terminal do TWRP `dmesg | grep -i ramoops`,
   `ls -la /sys/fs/pstore/`, nó em `/proc/device-tree/reserved-memory/`;
   depois voltar pro Android e procurar o marcador. Três desfechos,
   todos úteis: TWRP lê (vira leitor preferido, lê antes de restaurar)
   / não lê mas marcador sobrevive (leitura pelo v14 é segura) /
   marcador some (TWRP pisa na região — **parar e redesenhar a
   leitura antes de qualquer flash**).
4. Registrar o resultado (foto/print) e só então, com cópia guardada
   em `/sdcard/pstore-canario/`, limpar os arquivos de
   `/sys/fs/pstore` — pra qualquer `*-ramoops-*` depois do teste ser
   inequivocamente do 5.10. Limpeza é unlink e **apaga a zona de
   verdade**: só depois da cópia conferida, nunca antes.

### 3.4 Decisão dtbo/vbmeta fechada antes (não no dia, não no susto)

Estado conhecido: `qcom,board-id` omitido de propósito no DTS novo
(os 9 overlays stock são SM-A015F `<0xb 0xf1..0xf9>`, o da unidade
SM-A015M não foi confirmado — não inventar); DTBO stock pode não
aplicar sobre o DTB novo (símbolos downstream não casam) e isso, no
primeiro boot, é aceitável e até desejável como isolamento: o nó
ramoops do escritor está no DTB novo, o do leitor vem do overlay no
boot v14. **Decisão deste roteiro: 1º teste só troca `boot`;
dtbo/vbmeta/prism/optics stock intocados.** Se o coordenador quiser
outra coisa (regerar DTBO, zerar vbmeta etc.), isso é outro roteiro,
com backup dessas partições incluído — parar e reescrever antes.

### 3.5 Artefatos no aparelho, hashes conferidos, linha de base

1. No A01 (ex.: `/sdcard/kernels/`), presentes e com sha256 conferido
   **no aparelho** (`sha256sum` no Termux/TWRP) batendo com a VM:
   - teste: `boot-a01q-v15-510-gki-degrau2.img` —
     `c959b672b37851bdb787d9a0b953dd81ada963274d8ed5873528a1fdfa452efc`
   - rollback preferido: `boot-a01q-v14-oc.img` —
     `ff2fd20e9977a0c58c2ff04c63a3c3747a769f8600033650651d1f4d3c0dd8cc`
     (ou o zip `a01q-kernel-v14-oc-twrp.zip` —
     `2f233c39829d86c13b85392c1476e953febfd30daf65f2d24024897af60fa1a9`)
   - rollback reserva: `boot-a01q-v13-clean-ksu-modern.img` —
     `f453dc6163cf2b74b6248ff359ba21aafc119e795d75fefa796b1704641d32fc`
     (ou `a01q-kernel-v13-clean-ksu-modern-twrp.zip` —
     `18c289e1e24c60130a6d925c19c152879131686b3929b84e640abb45b483fe4d`)
   Hash divergente em qualquer um = parar, recopiar, reconferir.
   Não flashar arquivo "parecido" nem renomeado sem hash.
2. Linha de base do v14 filmada com cronômetro (boot normal: quando
   vibra, quando acende, quanto até o Android) — sem ela, vibração
   do ABL vira falso sinal do 5.10.
3. Bateria **>50%** (trava dura; na prática, quanto mais cheia,
   melhor: o degrau 2 **não tem driver de charging** — PMI632 ficou
   pro degrau 4 — então não contar com o carregador repondo carga
   durante o boot 5.10; plugado ele fica por hábito/segurança do
   flash e da leitura no v14). Cabo/carregador conhecidos bons,
   iPhone pronto pra filmar, cronômetro, papel pra anotar tempos.

## 4. Dia do teste — passo a passo

### Fase A — conferência verbal (2 minutos, antes de tocar em flash)

Ler em voz alta e confirmar um por um: ordem da Lizi pra este boot;
backup TWRP novo existe, onde está, fora do SD formatado; canário
aprovado (e qual é o leitor: TWRP ou v14); bateria >50% e carregador
plugado; hashes dos três artefatos conferidos; só `boot` muda;
um boot só, depois lê. Qualquer "acho que sim" = parar e conferir
de verdade.

### Fase B — flash só do Boot (TWRP)

Risco antes do comando: flashar a partição errada (recovery/dtbo/
vbmeta) ou o arquivo errado é o erro que este roteiro existe pra
evitar; o caminho é a GUI do TWRP, não `dd` em terminal.

1. Entrar no rcvr3 (Volume+ + Power; soltar Power no logo, manter
   Volume+ até o TWRP), carregador plugado.
2. (Opcional, recomendado) Terminal do TWRP:
   `sha256sum /sdcard/kernels/boot-a01q-v15-510-gki-degrau2.img` e
   conferir com §3.5 na tela, fotografar.
3. Install → **Install Image** → selecionar
   `boot-a01q-v15-510-gki-degrau2.img` → marcar **somente Boot** na
   lista de partições → conferir nome do arquivo e partição na tela
   de confirmação → swipe. **Não** marcar recovery/dtbo/vbmeta;
   não instalar zip nenhum junto; não fazer wipe de nada.
4. Ao terminar sem erro: **não** rebootar no automático sem o
   cronômetro/filmagem prontos. Voltar à tela inicial do TWRP,
   posicionar o A01 (mesa dura, tela visível), iniciar filmagem e
   cronômetro, e só então Reboot → System. O t=0 é o toque em
   System (anotar também quando o logo aparece).
5. Erro no flash (arquivo recusado, tamanho, qualquer mensagem
   vermelha): parar, fotografar a tela, **não** tentar de novo com
   outro arquivo/método no impulso. O aparelho ainda está com o
   boot anterior ou com flash parcial desconhecido — decisão é do
   coordenador com a foto na mão; na dúvida, restaurar só o Boot
   v14 e encerrar a sessão.

### Fase C — observação (janela fechada, sem tocar nos botões)

Não apertar botão nenhum durante a janela (aperto vira variável e
Volume−+Power é o force-off). Anotar com tempo: logo, vibração,
tela preta/acende, reboot sozinho, fastboot (fastbt01), qualquer
texto, aquecimento perceptível na traseira (tocar de leve, sem
segurar), USB enumerando se estiver no PC.

| Tempo | Leitura |
|---|---|
| ~0–13 s | Janela do watchdog: cair em fastboot por volta de ~13 s = bite sem pet / morte cedo — sintoma conhecido (v7–v10), ABL estacionando em fastboot é ele trabalhando, não brick. Anotar o segundo exato. |
| 13–60 s | Passou do bite: kernel provavelmente petando o watchdog ou já morto de um jeito que não reseta. Logo parado aqui ainda não diz nada sozinho. |
| 60 s–3 min | Se nada mudar, é hang/panic parado (`PANIC_TIMEOUT=0`) ou init travado. **Teto da observação: 3 minutos** sem progresso visível — depois disso, force-off e leitura; ficar olhando logo não gera evidência e só gasta bateria sem charging. |
| Reboot loop | Reconheceu o segundo ciclo (logo de novo sem ninguém tocar): force-off **imediatamente** — cada ciclo sobrescreve o ramoops do anterior. Contar quantos ciclos houve. |
| Android subiu | Surpresa boa, conduta de laboratório: fotografar a tela, **não** abrir app, não instalar/atualizar nada (não há KernelSU no 5.10 — manager v3.2.0 vai dizer não instalado, é esperado; não trocar manager), copiar pstore + `dmesg` + `uname -a` na hora, e parar pra reportar antes de rebootar. Um boot que sobe também é um boot só até o log estar guardado. |

Sinais de parar na hora, sem esperar a janela: aquecimento forte,
cheiro, inchaço, som estranho, tela com artefato de hardware —
force-off imediato (Fase D) e sessão encerrada depois do rollback.

### Fase D — sair do boot de teste e ler o ramoops

A leitura é **logo em seguida**: RAM sem ECC degrada desligada e
cada boot intermediário é risco de pisar na evidência. Não deixar o
aparelho desligado por horas "pra ler depois".

1. Force-off: **Volume− + Power por ~10 s** (s2 do PMIC; funciona com
   kernel travado, em panic ou em fastboot). Soltar quando apagar/
   vibrar. Se caiu em fastboot, é o mesmo force-off — **não**
   flashar nada pelo fastboot nativo da Samsung; rollback é pelo
   TWRP, como combinado.
2. Entrar no rcvr3 (Volume+ + Power, soltar Power no logo, manter
   Volume+), carregador plugado.
3. Conforme o canário (§3.3):
   - **TWRP provado leitor:** ler e copiar **antes** de restaurar
     qualquer coisa: `ls -la /sys/fs/pstore/`, copiar tudo pra
     `/sdcard/pstore-510/` (ou `adb pull`), `sha256sum` da cópia.
     Só depois restaurar o Boot v14 e bootar o Android.
   - **Leitor é o v14:** restaurar **só o Boot v14** (Restore do
     backup novo marcando só Boot, ou Install Image/zip do v14
     conhecido — o que estiver mais à mão e conferido), reboot pro
     Android e, **primeira ação, antes de abrir qualquer app**,
     copiar o pstore no Termux:
     ```sh
     su
     ls -la /sys/fs/pstore/
     mkdir -p /sdcard/pstore-510 && cp -a /sys/fs/pstore/. /sdcard/pstore-510/
     ls -la /sdcard/pstore-510/ && sha256sum /sdcard/pstore-510/*
     tail -n 50 /sdcard/pstore-510/console-ramoops-0
     ```
     Se `/sys/fs/pstore` estiver vazio/não montado:
     `mount -t pstore pstore /sys/fs/pstore` e listar de novo.
     Continuou vazio: fotografar o `ls` e o
     `dmesg | grep -i ramoops` — vazio também é resultado (§6).
4. **Não apagar** nada de `/sys/fs/pstore` e **não rebootar** antes
   da cópia estar conferida e fora do aparelho (mandar arquivos +
   foto do tail pra análise). A foto do boot leitor protege o arquivo
   só até o próximo reboot; unlink zapa a zona de verdade.
   `dmesg-ramoops-0.enc.z` é o esperado — mandar como está.
5. Só com a cópia guardada: limpar o pstore se quiser, e fechar a
   sessão com o registro da §8 preenchido.

### Fase E — rollback confirmado (a sessão só acaba aqui)

1. Android no v14 bootando normal: conferir `uname -a` (4.9),
   tela/touch/Wi-Fi básicos, bateria, e o par KernelSU de sempre
   (manager v3.2.0 com os kernels 4.9 — nada foi trocado).
2. Se o v14 não bootar: force-off, rcvr3, restaurar **só o Boot
   v13** (img/zip conferido) e repetir a conferência. v13 e v14 são
   ambos 4.9 e leitores de pstore equivalentes; a leitura da Fase D
   pode ser feita no v13 se for ele quem voltar.
3. Se nem TWRP entrar: repetir force-off + combo do rcvr3 com calma
   (carregador plugado, tempos completos). Fastboot estacionado é
   estado seguro, não emergência. Combo de download mode (dwn) **não
   está confirmado** nos registros — não improvisar Odin/download
   sem decisão explícita nova; parar, deixar o aparelho como está
   (desligado ou em fastboot, com carga) e chamar o coordenador.
   Restore completo (prism/boot/recovery/data) e Format Data são
   último recurso do plano de papel, fora deste roteiro — só com
   ordem nova e sabendo que restore de `data` sobrescreve dado novo.

## 5. Rollback v13/v14 — resumo de bolso

- Preferido: **v14** (`boot-a01q-v14-oc.img`, hash em §3.5) — é o
  kernel do dia a dia e o leitor desenhado.
- Reserva: **v13** (`boot-a01q-v13-clean-ksu-modern.img`) se o v14
  falhar por qualquer motivo.
- Sempre **só Boot**, pelo TWRP, bateria >50%/carregador. Nunca
  `data`, nunca Magisk, nunca fastboot flash, nunca "aproveitar e
  atualizar" outra partição no mesmo swipe.

## 6. Como interpretar o que voltar

- **`console-ramoops-0` com log 5.10 e corte seco:** o caso bom. O
  corte é onde travou/panicou; cruzar com o tempo anotado e com o
  `dmesg-ramoops-0.enc.z` decodificado na VM.
- **Console só com log do 4.9 / nada do 5.10:** ou morreu antes do
  postcore (decompressão, MMU, GIC/timer — cedo demais pro ramoops)
  ou a região foi zerada/pisada no caminho. O canário separa as
  hipóteses: se ele sobreviveu ao mesmo caminho de reset, a morte
  foi cedo no kernel.
- **Pstore vazio/ausente no leitor:** idem, ou backend não registrou
  (nó ausente na unidade). O `dmesg | grep -i ramoops` do leitor diz
  se ele enxergou a região.
- **Log 5.10 seguido de log 4.9 misturado:** reboot do leitor antes
  da cópia, ou o boot de teste rebootou sozinho e escreveu por cima.
  O que restou do 5.10 ainda pode servir; registrar o que houve.
- **Fastboot em ~13 s sem log:** watchdog bite antes do ramoops
  registrar ou sem pet — investigação vai pra cedo (clocks/cola),
  não pra driver. Tempo até cair já é dado; por isso o cronômetro.

## 7. Critérios de parada (hard stops)

**Antes do flash — qualquer um cancela a sessão:**
sem ordem explícita da Lizi pra este boot; backup TWRP novo ausente,
não conferido, ou só no SD formatado; canário não feito/falhado ou
TWRP pisando na região; decisão dtbo/vbmeta em aberto; bateria
≤50%; hash de qualquer artefato divergente ou arquivo ausente no
aparelho; roteiro/filmagem/cronômetro não prontos; pressa/cansaço
de quem está executando.

**Durante:** erro de flash; dúvida sobre arquivo/partição na tela de
confirmação (na dúvida, cancela o swipe — conferir é grátis, desfazer
não); aquecimento forte/cheiro/inchaço; reboot loop (force-off no
segundo ciclo); 3 minutos sem progresso (force-off e leitura);
qualquer impulso de "bootar de novo pra ver" — esse é exatamente o
que não se faz.

**Depois:** não apagar pstore nem rebootar o leitor antes da cópia
conferida fora do aparelho; não empilhar segundo teste/mudança na
mesma sessão sem o log lido e a decisão registrada; rollback não
confirmado (Fase E) = sessão não encerrada.

## 8. Registro pós-teste (preencher na hora)

| Campo | Valor |
|---|---|
| Data/hora, bateria início/fim | |
| Hash conferido do img flashado | |
| t logo / vibração / tela / queda / fastboot / loop (s) | |
| Sintoma final e como saiu (force-off/bite/reboot) | |
| Leitor usado (TWRP/v14/v13) e caminho | |
| Arquivos copiados + tamanhos + sha256 | |
| Últimas linhas do console-ramoops-0 (foto) | |
| Rollback confirmado (`uname -a`, uso normal) | |
| Desvios do roteiro (o que foi diferente e por quê) | |

## 9. Riscos residuais honestos (não verificados)

Compilar não prova boot: probe de eMMC/USB/SPMI, clocks, tensões,
watchdog petando, ramoops sobrevivendo ao bite/force-off na unidade,
ABL aplicando (ou não) o DTBO stock sobre o DTB novo, polaridade do
CD do SD, calibração TSENS e board-id F↔M seguem abertos até este
teste — é pra isso que ele existe. O desenho protege o que dá pra
proteger (backup, canário, um boot só, leitura imediata, rollback só
Boot); o resto é o circo funcionando como combinado: diversão,
supervisionada, com a evidência voltando pra VM antes de qualquer
próximo degrau.
