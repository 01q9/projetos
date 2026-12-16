# Roteiro — identidade da unidade no kernel 4.9 (v14-oc)

Degrau 4, frente 13. **Pra Lizi rodar no A01, no Termux com o root
que ela já tem (KernelSU no v14-oc). Nada foi executado por mim,
sem SSH, sem flash, sem push.** É só coleta de leitura pra fechar
o que o degrau 3 deixou em aberto: qual dos 17 painéis candidatos
do DTBO é o da unidade dela (SM-A015M; o DTBO local é de SM-A015F),
qual touch ela tem (FT5446@0x38 ou GT1151Q@0x14), o board-id real
e o perfil de bateria Samsung (ainda não confirmado) que limita o
charging PMI632 do degrau 4.

## Avisos de risco (antes de colar qualquer coisa)

- **Só leitura.** Nenhum comando escreve em `/sys`, `/proc` ou
  partição, nenhum apaga, nenhum reinicia, nenhum flasha. A única
  escrita é criar **um arquivo de texto** em `/sdcard/` com a
  saída coletada. Se algum comando pedir pra escrever em outro
  lugar, não é este roteiro — para e me mostra.
- **Root só pra ler.** O `su`/`tsu` é porque `dmesg` e parte do
  `/sys` não abrem sem root no Android. Se o KernelSU mostrar o
  prompt de permissão pro Termux, é esse acesso de leitura que
  você está autorizando — nada além disso roda.
- **Privacidade do arquivo:** o script já risca o número de série
  (`serialno=`) da cmdline e do getprop antes de gravar. Mesmo
  assim o arquivo descreve o aparelho em detalhe: manda só aqui
  no nosso chat, não posta em lugar público.
- **Não precisa rebootar pra primeira rodada.** Roda do jeito que
  o aparelho está. Só um porém: as linhas de painel/touch do
  `dmesg` são do boot e podem já ter saído do anel de log se o
  aparelho está ligado há muito tempo. Se as seções de `dmesg`
  voltarem vazias, aí sim vale um reboot normal (salva o que
  estiver aberto antes) e rodar de novo logo que o Android subir.
  Reboot é decisão sua, não é passo obrigatório.
- Bateria e carregador não são críticos aqui (não é flash), mas
  se estiver abaixo de uns 20% pluga o carregador antes, só pra
  não desligar no meio da coleta.
- Colar o bloco inteiro de uma vez no Termux: ele é um bloco só,
  feito pra isso. Não cola linha por linha (as chaves `{ ... }`
  precisam fechar pra saída ir pro arquivo).

## Como rodar

1. Abre o Termux no A01.
2. Sobe pra root do jeito que você já faz (`tsu`, ou `su`).
   Confirma que o prompt virou root antes de colar.
3. Cola o bloco único abaixo inteiro e aperta Enter.
4. No fim ele imprime o nome do arquivo criado, o tamanho e o
   sha256. Anota/confere esse nome — é esse arquivo que volta
   pra mim (ver "Como mandar de volta").

## Bloco único (copiar inteiro)

```sh
OUT="/sdcard/identidade-a01-$(date +%Y%m%d-%H%M).txt"
{
echo "===== IDENTIDADE A01 (kernel 4.9 / v14-oc) ====="
date
echo
echo "----- uname -----"
uname -a
cat /proc/version 2>/dev/null
echo
echo "----- getprop (boot/produto/build, sem serial) -----"
getprop 2>/dev/null | grep -E '^\[ro\.(boot|product|build|hardware)' | grep -vi serial
echo
echo "----- /proc/cmdline (serial riscado) -----"
cat /proc/cmdline 2>/dev/null | sed -E 's/(serialno=)[^ ]+/\1<redigido>/g'
echo
echo "----- device-tree: raiz -----"
ls /proc/device-tree/ 2>/dev/null
echo "-- model --"
tr '\0' '\n' < /proc/device-tree/model 2>/dev/null
echo "-- compatible --"
tr '\0' '\n' < /proc/device-tree/compatible 2>/dev/null
echo "-- arquivos *board* na raiz (hex) --"
for f in /proc/device-tree/*board* /proc/device-tree/chosen/*board*; do
  [ -f "$f" ] || continue
  echo "[$f]"
  od -An -tx1 "$f" 2>/dev/null
  tr '\0' '\n' < "$f" 2>/dev/null
done
echo
echo "----- dmesg: painel/display -----"
dmesg 2>/dev/null | grep -iE 'panel|mdss|dsi|fb0|backlight|lcdb' | head -n 200
echo
echo "----- dmesg: touch/input -----"
dmesg 2>/dev/null | grep -iE 'touch|ft5|ft5446|goodix|gt1|input' | head -n 200
echo
echo "----- dmesg: bateria/charging -----"
dmesg 2>/dev/null | grep -iE 'battery|charger|charging|smb|qpnp|fuel|bms|pmi632' | head -n 200
echo
echo "----- graphics/backlight (sysfs) -----"
ls /sys/class/graphics/ /sys/class/backlight/ /sys/class/drm/ 2>/dev/null
for f in /sys/class/graphics/fb0/msm_fb_panel_info \
         /sys/class/graphics/fb0/modes \
         /sys/class/graphics/fb0/virtual_size \
         /sys/class/graphics/fb0/bits_per_pixel; do
  [ -f "$f" ] || continue
  echo "[$f]"
  cat "$f" 2>/dev/null
done
echo
echo "----- power_supply -----"
for d in /sys/class/power_supply/*; do
  [ -d "$d" ] || continue
  echo "== $d =="
  for k in type status health present capacity voltage_now \
           voltage_max_design voltage_min_design current_now \
           temp charge_full charge_full_design charge_counter \
           technology model_name manufacturer cycle_count; do
    [ -f "$d/$k" ] && echo "$k=$(cat "$d/$k" 2>/dev/null)"
  done
  echo "-- uevent --"
  cat "$d/uevent" 2>/dev/null
done
echo
echo "----- i2c devices -----"
ls -l /sys/bus/i2c/devices/ 2>/dev/null
for d in /sys/bus/i2c/devices/*; do
  [ -e "$d" ] || continue
  echo "== $(basename "$d") name=$(cat "$d/name" 2>/dev/null) modalias=$(cat "$d/modalias" 2>/dev/null)"
  [ -e "$d/of_node" ] && echo "   of_node=$(readlink "$d/of_node" 2>/dev/null)"
  [ -f "$d/of_node/compatible" ] && echo "   compatible=$(tr '\0' ' ' < "$d/of_node/compatible" 2>/dev/null)"
done
echo
echo "----- input devices -----"
cat /proc/bus/input/devices 2>/dev/null
ls /sys/class/input/ 2>/dev/null
for d in /sys/class/input/input*; do
  [ -d "$d" ] || continue
  echo "== $(basename "$d") name=$(cat "$d/name" 2>/dev/null) vendor=$(cat "$d/id/vendor" 2>/dev/null) product=$(cat "$d/id/product" 2>/dev/null)"
done
echo
echo "===== FIM ====="
} > "$OUT" 2>&1
echo "Arquivo criado: $OUT"
wc -l "$OUT"
sha256sum "$OUT" 2>/dev/null
echo "Manda esse arquivo de volta (documento, nao print)."
```

Se o `sha256sum` não existir no Termux ele só pula (a linha some),
o arquivo continua válido. Se o arquivo sair com pouquíssimas
linhas, provavelmente colou sem root — sobe pra root e roda de
novo; cada rodada cria um arquivo novo com a hora no nome, não
sobrescreve a anterior.

## O que cada saída decide

| Seção | O que procuro nela | O que ela decide |
|---|---|---|
| `uname` / `/proc/version` | Confirma que rodou no v14-oc (4.9) mesmo | Que a identidade é da unidade real, não de outro kernel/ROM |
| `getprop ro.boot.*` | `ro.boot.hardware`, bootloader, `ro.product.*` (modelo SM-A015M) | Amarra a unidade ao modelo/variante certos; o DTBO local é SM-A015F, então não dá pra assumir que ele descreve esta placa |
| `/proc/cmdline` | `mdss_mdp.panel=...` (nome do painel que o bootloader escolheu) e parâmetros de board | **Identidade do painel**: casa um dos 17 candidatos do DTBO (720x1520@60, 3 lanes) com a unidade, ou mostra um 18º que não estava no DTBO local. É a entrada do driver de painel do degrau 3.5 |
| device-tree `model`/`compatible`/`*board*` | Modelo da placa e board-id em hex | Qual overlay/board o ABL aplicou de verdade; decide se o DTS 5.10 precisa de board-id próprio e qual r0x vale pra esta unidade |
| `dmesg` painel/display | Nome do painel probado, DSI, backlight/LCDB | Confirma (ou contradiz) o painel da cmdline e mostra o caminho de backlight PWM/LCDB que o 4.9 usa — referência pro backport 3.5 |
| `dmesg` touch/input | Driver que probou: FT5446 ou Goodix GT1151Q | **Identidade do touch**: qual dos dois nós dual-source sai do `disabled` no DTS e qual driver entra no config |
| `dmesg` bateria/charging | SMB/QG/PMI632, perfil carregado | Se o perfil de bateria que o 4.9 usa é o Samsung esperado ou outro — base do limite de charging do degrau 4 |
| graphics/backlight sysfs | `msm_fb_panel_info`, modes, resolução | Segunda confirmação do painel (nome/resolução pelo sysfs, sem depender do anel do dmesg) |
| `power_supply/*` | `model_name`, `technology`, `charge_full(_design)`, `voltage_max_design`, `capacity`, `voltage_now`, `temp`, `cycle_count` + `uevent` inteiro | **Perfil de bateria**: capacidade de projeto e tensão máxima decidem o teto de FV (proposto 4.40V) e a corrente supervisionada (≤1.0A) do charging PMI632 no degrau 4. Unidades: `voltage_*` em µV, `charge_*` em µAh, `temp` em décimos de °C. Se `model_name`/`charge_full_design` vierem vazios, o perfil continua não confirmado e o teto fica conservador |
| i2c devices | Endereços presentes (`*-0038` = FT5446, `*-0014` = GT1151Q) + `name`/`compatible` de cada um | Confirma o touch pelo barramento (não só pelo log) e inventaria o resto do i2c3 e vizinhos pra não deixar nó errado habilitado no 5.10 |
| input devices | Nome/vendor/product de cada `input*` | Fecha a identidade do touch pelo lado do input e lista sensores/teclas que o 5.10 vai precisar um dia |

Seção vazia também é dado: por exemplo, `dmesg` de painel vazio
com cmdline trazendo `mdss_mdp.panel=` ainda identifica o painel;
`power_supply` sem `model_name` mantém o perfil em aberto e a
gente não chuta FV acima do teto conservador.

## Como mandar de volta

- Manda o **arquivo** `/sdcard/identidade-a01-<data>-<hora>.txt`
  aqui no chat, como documento/anexo — não como print nem foto
  da tela (print corta linha e eu não consigo greppar).
- Não edita o arquivo antes de mandar; se rodou duas vezes
  (ex.: antes e depois de um reboot), manda os dois e me diz
  qual é qual — o nome já tem a hora.
- Se o anexo falhar, me diz o nome exato do arquivo e o número
  de linhas que o bloco imprimiu, que a gente arranja outro
  caminho (GitHub é o plano B de sempre).
- Junto, só me confirma duas coisas que o script não sabe:
  estava com carregador plugado? E rodou logo depois de reboot
  ou com o aparelho ligado há horas? Isso muda como leio o
  `dmesg` e os valores de bateria.

## O que este roteiro NÃO faz

Não flasha, não reinicia, não escreve em `/sys`/`/proc`, não
apaga nada, não mexe em DTBO/vbmeta, não toca no backup TWRP.
Identidade coletada não libera flash do 5.10: isso continua
exigindo backup TWRP novo fora do SD formatado, bateria acima de
50%, carregador e ordem explícita sua, como no relatório do
degrau 3.
