# A01 — reconstruir Termux/Alpine/Flatpak/X11 depois da limpeza (2026-12-12)

Contexto: limpar os dados do Termux (2026-12-12) resolveu os reboots, mas
apagou Alpine, Flatpak, Calculadora e o script do Termux:Boot. O kernel v7
continua no aparelho (WiFi, USER_NS, KernelSU-Next 1.1.1/driver 12851 e
statx com MNT_ID já confirmados). Isto aqui só repõe o userspace, na ordem
que já funcionou, sem restaurar config velha.

## 0. Antes de qualquer flash futuro (não é pra agora)

Backup do boot do v7 no TWRP com nome próprio (`boot-v7-bom`) ainda não foi
confirmado. Não precisa pra este roteiro — nenhum passo abaixo flasha nada.
Só não flasha kernel novo (overclock incluso) antes desse backup.

## 1. Zygisk na mão (jeito que o Lizi escolheu)

Risco antes: rodar as etapas tarde pode reiniciar apps abertos; roda uma
vez só depois do boot, e NÃO usa `stop`/`ctl.stop zygote` sem SSH/adb —
o Termux morre junto e não sobra onde digitar `start` (já aconteceu).

```
tsu
/data/adb/ksud post-fs-data
/data/adb/ksud services
/data/adb/ksud boot-completed
```

Confira no app do Zygisk Next se ele mostra Running.

## 2. Termux limpo: pacotes base

Risco: nenhum além de download. Não restaura backup/config antiga do
Termux — foi dado corrompido que causava reboot ao abrir.

```
pkg install proot-distro tsu wget
proot-distro install alpine
```

## 3. Alpine + Flatpak

```
proot-distro login alpine
apk add flatpak
bwrap --version
```

Se `bwrap --version` mostrar 0.13.x, troca pelo 0.12.0 (última versão sem
`mount_setattr`, que o kernel 4.9 não tem; Flatpak 1.18 exige bwrap >= 0.10,
então 0.8.0 não serve). Direto do Alpine v3.22 oficial, sem depender de
link temporário:

```
wget https://dl-cdn.alpinelinux.org/alpine/v3.22/main/aarch64/bubblewrap-0.12.0-r0.apk
apk add --allow-untrusted bubblewrap-0.12.0-r0.apk
bwrap --version
```

Tem que sair `bubblewrap 0.12.0`. SHA-256 esperado do .apk (conferido na VM
em 2026-12-12, arquivo em `~/workspace/a01-kernel-v5/flatpak-fix/`):
`b462e8a98f67ffb3fdc714d3c8ee0663cced8bf45c92b574a945effa854cdbbb`

AVISO: NÃO roda `apk upgrade` depois — ele volta o bwrap pro 0.13.x e o
Flatpak quebra de novo com erro de `mount_setattr`.

## 4. Calculadora (teste que já passou no v7)

```
flatpak remote-add --user --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo
flatpak install --user -y flathub org.gnome.Calculator
```

Esperado: "Installation complete" (foi o que aconteceu em 2026-12-11 no v7).
Se der erro de statx de novo, para e manda o erro exato — não mexe em mais
nada antes.

Nota honesta: `flatpak run` direto ainda falhava no passo sandbox/ldconfig
dentro do proot. O que funcionou foi rodar o binário direto com o loader do
runtime (passo 5). Isso não mudou com a limpeza.

## 5. X11 + Calculadora gráfica (retry que ficou pendente)

No Termux, fora do Alpine (app Termux:X11 já faz parte do "exército"):

```
pkg install x11-repo
pkg install termux-x11-nightly
termux-x11 :0 &
```

Abre o app Termux:X11, volta ao Termux e entra no Alpine com o socket:

```
proot-distro login alpine --bind /data/data/com.termux/files/usr/tmp/.X11-unix:/tmp/.X11-unix
```

Dentro do Alpine:

```
export DISPLAY=:0
R=/root/.local/share/flatpak/runtime/org.gnome.Platform/aarch64/51/active/files
A=/root/.local/share/flatpak/app/org.gnome.Calculator/current/active/files
export GSETTINGS_SCHEMA_DIR=$A/share/glib-2.0/schemas:$R/share/glib-2.0/schemas
export XDG_DATA_DIRS=$A/share:$R/share:/usr/share
$R/lib/ld-linux-aarch64.so.1 --library-path $A/lib:$R/lib:$R/lib/aarch64-linux-gnu $A/bin/gnome-calculator &
```

Se a janela abrir no Termux:X11, o ciclo Flatpak+X11 fechou. Aí sim vale
pensar em GNOME de verdade (pesado pra 2 GB — desktop leve primeiro).

## O que NÃO fazer

- Não restaurar dados/config antigos do Termux.
- Não `apk upgrade` no Alpine (bwrap volta pro 0.13.x).
- Não flashar nada antes do backup `boot-v7-bom` no TWRP.
- KernelSU fica no 1.1.1/driver 12851 — v3 não compila no kernel 4.9 e o
  manager tem que casar com o driver.
- WireGuard e port 5.10: fora do roteiro, só quando o Lizi pedir.
