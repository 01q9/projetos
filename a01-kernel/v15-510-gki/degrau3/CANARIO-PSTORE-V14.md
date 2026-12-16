# Canário pstore no v14 — roteiro descrito, NÃO executado (degrau 3)

Data: 2026-12-15. Frente: provar, antes do 1º boot 5.10, que o ramoops
persiste e que o v14 (4.9) lê o que um kernel anterior escreveu.
**Nada foi executado, sem SSH, aparelho intocado.** Só leitura offline
da VM: `degrau2/RELATORIO-DEGRAU2.md`, patch 0002, fragmento degrau2,
`.config` do degrau 2, árvore v14 (`a01-kernel-v14-oc/kernel-src`) e
ACK 5.10 (`common-android13-5.10/fs/pstore/ram.c`).

## Por que o canário é o portão do 1º boot 5.10

Sem UART, a única evidência cedo de "kernel 5.10 vivo" é o ramoops.
Se a persistência/leitura não estiver provada **antes**, um pstore
vazio depois do boot 5.10 é ambíguo: kernel morreu antes do probe,
bootloader limpou a RAM, layout divergiu, ou o leitor (v14/TWRP)
apagou/sobrescreveu. O canário v14→v14 elimina as três últimas
causas e deixa o vazio significar só "morreu cedo demais".

## Fatos offline que o canário vai confirmar no aparelho

- Layout idêntico nos dois lados (conferido no fonte, não no device):
  `ramoops@9fb00000`, 1 MiB, record/console/ftrace/pmsg = 256 KiB
  cada, sem ecc. Vem do overlay stock
  (`samsung-sdm439-qrd-r01-overlay.dts:4243`, idem r02–r09) e o
  degrau 2 copiou literal pro DTS novo.
- Ordem interna das sub-regiões é a mesma no driver 4.9 e no 5.10
  (dmesg → console → ftrace → pmsg, `fs/pstore/ram.c` dos dois):
  dmesg @0x9fb00000 (1 record só: 1 MiB − 768 KiB = 256 KiB),
  console @0x9fb40000, ftrace @0x9fb80000, pmsg @0x9fbc0000.
  Ou seja: se o endereço base casar, o resto casa por construção.
- Config v14 (`a01q_open_defconfig:4695-4702`): PSTORE,
  PSTORE_ZLIB_COMPRESS, PSTORE_CONSOLE, PSTORE_PMSG,
  PSTORE_PMSG_SSPLOG, PSTORE_RAM — tudo =y.
- Config 5.10 degrau 2: PSTORE/CONSOLE/PMSG/RAM =y,
  PANIC_TIMEOUT=0, LOG_BUF_SHIFT=19, mas compressão é
  **deflate cru** (PSTORE_DEFLATE_COMPRESS_DEFAULT) contra o
  **zlib** do v14. Consequência: o record de panic do 5.10 chega
  no v14 como `dmesg-ramoops-0.enc.z` ilegível direto — copiar o
  arquivo cru e decodificar offline na VM. **Console e pmsg não
  são comprimidos**: são a evidência primária, texto puro.
- `console-ramoops-0`/`pmsg-ramoops-0` expõem o snapshot do boot
  **anterior** (old_log tomado no probe). No boot atual eles não
  mostram o que acabou de ser escrito, e no próximo reboot o
  snapshot é substituído. Regra operacional: leu, copiou na hora;
  reboot extra destrói a evidência.

## Pré-condições (antes de qualquer comando)

1. Bateria >50%, carregador plugado, trabalho salvo (vai rebootar).
2. Nonce único gerado na hora e anotado fora do aparelho, ex.
   `CANARIO-PSTORE-A01-<data>-<8 chars aleatórios>`. Sem nonce,
   log velho vira falso positivo.
3. Backup TWRP novo fora do SD formatado continua sendo
   pré-requisito do **flash** 5.10; o canário em si não flasha
   nada, mas não substitui o backup.

## Fase 0 — inventário somente-leitura no v14

Risco antes: nenhum comando escreve; root via KernelSU no Termux.
**Proibido `rm` em `/sys/fs/pstore`** — unlink apaga o record da
RAM persistente, é a única forma boba de destruir a evidência.

```sh
su
uname -a
cat /proc/cmdline
mount | grep pstore
ls -la /sys/fs/pstore/
dmesg | grep -iE 'ramoops|pstore'
for f in mem_address mem_size record_size console_size ftrace_size pmsg_size ecc; do
  echo "$f=$(cat /sys/module/ramoops/parameters/$f 2>/dev/null)"
done
ls -l /dev/pmsg0
ls -la /data/misc/pstore/ 2>/dev/null
```

Esperado: pstore montado em `/sys/fs/pstore`, linha do dmesg
`ramoops: using 0x100000@0x9fb00000, ecc: 0`, parâmetros
mem_address=0x9fb00000 (ou decimal equivalente), mem_size=1048576,
tamanhos 262144, ecc=0, `/dev/pmsg0` existe.

Risco antes: copiar baseline é só leitura+escrita em /sdcard;
não apaga nada do pstore.

```sh
mkdir -p /sdcard/canario-pstore/baseline
cp -a /sys/fs/pstore/. /sdcard/canario-pstore/baseline/ 2>/dev/null
ls -la /sdcard/canario-pstore/baseline/
```

**Portão:** se pstore não montou, backend não é ramoops, ou
mem_address ≠ 0x9fb00000 → parar. Canário inválido e, pior, o
layout assumido pelo degrau 2 estaria errado; investigar offline
antes de qualquer boot 5.10. Se `/data/misc/pstore` tiver cópias
e o `/sys/fs/pstore` estiver vazio, o Android pode estar
copiando-e-apagando no boot — registrar, muda onde procurar
depois do 5.10.

## Fase 1 — escrever o canário (console + pmsg)

Risco antes: escrever em `/dev/kmsg` é só uma linha de printk;
escrever em `/dev/pmsg0` anexa no anel pmsg e pode sobrescrever
pmsg antigo (baseline já copiada). Nenhum dos dois panica, flasha
ou apaga record.

```sh
NONCE=CANARIO-PSTORE-A01-<data>-<aleatorio>   # o anotado fora
printf '<6>%s inicio\n' "$NONCE" > /dev/kmsg
printf '%s inicio\n' "$NONCE" >> /dev/pmsg0
dmesg | grep "$NONCE"
```

`dmesg` mostrar o nonce prova só que o printk entrou — **não**
prova persistência. E o nonce NÃO deve aparecer ainda em
`/sys/fs/pstore/console-ramoops-0` (snapshot é do boot anterior);
se aparecer, algo está fora do modelo, registrar.

## Fase 2 — reboot quente normal, v14→v14

Risco antes: reboot normal perde trabalho não salvo; `sync`
antes reduz risco de fs. **Não** desligar, **não** force-off
longo (Vol- + Power 10 s), **não** tirar bateria: ramoops vive
em RAM, perda de energia = canário morto por construção e teste
inválido. Também não ir pra recovery/download nesta rodada —
isso é a fase 3, separada de propósito.

```sh
sync
printf '<6>%s pre-reboot\n' "$NONCE" > /dev/kmsg
printf '%s pre-reboot\n' "$NONCE" >> /dev/pmsg0
sync
reboot
```

## Fase 2b — leitura pós-reboot (imediata, antes de outro reboot)

Risco antes: só leitura e cópia. Fazer assim que o Android subir,
antes de qualquer outro reboot — o próximo reboot substitui o
snapshot e apaga a prova.

```sh
su
ls -la /sys/fs/pstore/
grep -a "$NONCE" /sys/fs/pstore/console-ramoops-0
grep -a "$NONCE" /sys/fs/pstore/pmsg-ramoops-0
mkdir -p /sdcard/canario-pstore/pos-reboot
cp -a /sys/fs/pstore/. /sdcard/canario-pstore/pos-reboot/
sha256sum /sdcard/canario-pstore/pos-reboot/*
tail -c 2000 /sys/fs/pstore/console-ramoops-0
```

**Passou** se: nonce aparece em console **e** pmsg, e o tail do
console mostra as linhas de shutdown do boot anterior (anel
inteiro sobreviveu, não só o começo). Ausência de
`dmesg-ramoops-*` é o esperado — não houve crash, não é falha.

## Fase 3 — caminho de resgate (só depois da fase 2 passar)

O 1º boot 5.10 provavelmente não termina em reboot limpo: termina
em hang → bite do watchdog → ABL estacionado em fastboot, ou
reboot manual pro TWRP pra restaurar o v14. A fase 2 não prova
esse caminho. Duas sub-provas, nesta ordem:

### 3a. Sobrevive a estacionar no bootloader

Risco antes: `reboot bootloader` estaciona no fastboot do ABL;
saída conhecida é Vol- + Power (force-off) ou `fastboot reboot`
de outro host. Force-off longo pode cortar energia da RAM —
preferir `fastboot reboot` ou reboot curto pelo menu se houver;
se só houver force-off, registrar que esse caminho pode matar o
ramoops e que, no resgate real do 5.10, a saída do fastboot
precisa ser a mais "quente" possível.

```sh
# no v14, nonce novo:
printf '<6>%s pre-bootloader\n' "$NONCE2" > /dev/kmsg
sync; reboot bootloader
# esperar ~60 s estacionado, depois reboot pro sistema (fastboot reboot)
# de volta no v14: repetir a leitura da fase 2b com $NONCE2
```

### 3b. TWRP como leitor

Risco antes: bootar TWRP é rotina conhecida; o risco é o kernel
do TWRP não ter PSTORE_RAM/nó ramoops (pstore vazio lá) ou algum
script apagar records — por isso lá dentro é **só ler e copiar**,
nunca `rm`, nunca wipe. Se o TWRP não enxergar, não é desastre:
o leitor oficial continua sendo o v14, só fica proibido confiar
no TWRP pra colher log do 5.10.

```sh
# no v14, nonce novo, depois: reboot recovery
printf '<6>%s pre-twrp\n' "$NONCE3" > /dev/kmsg
sync; reboot recovery
# no TWRP (terminal/adb): mount | grep pstore; ls -la /sys/fs/pstore/
# se vazio e existir suporte: mount -t pstore pstore /sys/fs/pstore
# grep -a "$NONCE3" /sys/fs/pstore/console-ramoops-0
# cp -a /sys/fs/pstore/. /sdcard/canario-pstore/twrp/
# reboot pro sistema e reler no v14 (prova 2 resets seguidos)
```

## Fase 4 — panic deliberado: NÃO por padrão

Risco antes, e é por isso que fica fora: `echo c >
/proc/sysrq-trigger` panica na hora — fs sem sync (corrupção
possível mesmo com sync prévio), PANIC_TIMEOUT=5 no v14 reinicia
sozinho, e o sec_debug da Samsung pode desviar pra upload/
download mode em vez de boot normal. Só vale se a fase 2 falhar
(reboot limpo pode limpar o que um crash preservaria, ou
vice-versa) **e** a Lizi/coordenador decidirem explicitamente.
O record de panic em si já está coberto por construção: é o
`.enc.z` que se copia cru e decodifica na VM.

## Matriz de interpretação

| Resultado | Significado | Consequência pro 1º boot 5.10 |
|---|---|---|
| Fase 0 fora do esperado | Layout/backend diferente do assumido | Parar; corrigir DTS degrau 2 offline |
| Nonce em console+pmsg pós-reboot | Persistência + leitor v14 provados | Liberado (com backup TWRP + ordem dela) |
| Só pmsg, sem console | Anel console limpo/sobrescrito no reboot limpo | Evidência do 5.10 teria que vir de pmsg/record; investigar antes |
| Nada sobrevive ao reboot limpo | Bootloader/init limpa a RAM ou apaga records | Testar fase 4 (crash pode preservar); sem isso, pstore não é evidência confiável |
| 3a falha, 2 passa | Fastboot/force-off mata a RAM | Resgate do 5.10 não pode estacionar/forçar; planejar saída quente |
| 3b vazio, relê ok no v14 | TWRP não é leitor | Colher log só depois de restaurar v14, sem reboot extra |
| Pós-5.10: console com log 5.10 | Kernel vivo até onde o log alcança | Marco real do degrau 2 |
| Pós-5.10: pstore vazio (canário ok) | Morreu antes do probe do ramoops ou DTBO/ABL não entregou o nó | Culpa é do boot cedo, não do leitor |

## Regras que o canário impõe ao dia do 1º boot 5.10

1. Primeiro boot de volta no v14: copiar `/sys/fs/pstore` inteiro
   pra /sdcard **antes** de qualquer outro reboot, incluindo o
   `.enc.z` cru.
2. Não apagar record nenhum no v14/TWRP antes da cópia conferir
   (sha256 + grep do que se espera).
3. Saída de fastboot/download pelo caminho mais quente disponível.
4. Console/pmsg = leitura direta; dmesg record = decodificar na VM
   (deflate cru do 5.10 ≠ zlib do v14).

## Não verificado

Tudo no aparelho: probe real do ramoops no v14, comportamento do
init do LineageOS com records (copiar-e-apagar?), sobrevivência a
reboot limpo/bootloader/TWRP, e se o ABL aplica o DTBO stock
sobre o DTB novo do degrau 2 (decisão dtbo/vbmeta segue aberta).
Este roteiro é a descrição; executar exige ordem explícita.
