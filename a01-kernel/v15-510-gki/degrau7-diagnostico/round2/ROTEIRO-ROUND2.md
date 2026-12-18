# Round 2 — 5.10 degrau 7 + dtbo neutro AVB-NONE (2026-12-18)

Ordem da Lizi: "quero o round 2". Nada flashado pela VM, sem SSH.
Ela flasha pelo Moto G05 emprestado (odin4 ARM64), A01 em download.
Formato: dois tars separados por par, dtbo primeiro e boot depois,
SEM reboot entre eles; --check-only nos dois antes de qualquer escrita.
Tar ustar puro, entrada única dtbo.img/boot.img (casa com PIT 82
entradas, igual ao resgate que funcionou). Boot vai .tar.gz no GitHub
(contents API rejeita 75 MB); gunzip no Moto e conferir hash do tar.

## Arquivos GitHub a01-kernel/v15-510-gki/degrau7-diagnostico/round2/

| Arquivo | Tamanho | sha256 |
|---|---|---|
| AP_round2_1-dtbo-avbnone.tar | 8.396.800 | 514d69d1e3c966db1a4e049b7cb41654e4acc5cec840f4d866c00fef721aee64 |
| AP_round2_2-boot-510-degrau7.tar.gz | 14.367.051 | ce7fd4dd0e5b7bd325d3e99a82a0aff8414a60e798adcdcd08c142092444674b |
| AP_round2_2-boot-510-degrau7.tar (após gunzip) | 67.112.960 | e6f2545c94633f1a84b6431bae808cc22fe5c568367245a0eed2de5b72a24f16 |
| AP_volta_1-dtbo-stock.tar | 8.396.800 | 8afa62508a262010ee5467de32fb654a67d93d36e5e6e68846a7a9106e3320fd |
| AP_volta_2-boot-v14.tar.gz | 15.225.932 | c87478da6cba2af1111ab77e708fd56e66be4a664b86204f6bcedad46c4ef050 |
| AP_volta_2-boot-v14.tar (após gunzip) | 67.112.960 | 8f97261d71d5a3c7c4c690016dc1e0c210eb67f0555ed7d0fae5e2dbc870d67c |

Dentro: dtbo AVB-NONE 0f3ebfb1..., boot degrau7 ca9b5141...;
volta dtbo stock assinado d01e60ae... (o do resgate), boot v14
ff2fd20e... Tars combinados também existem na VM (52b61e0a.../
ae7431ee...), não são o caminho recomendado.

## ⚠️ Riscos ANTES dos comandos

- Um boot só, cronometrado/filmado. Bateria A01 >50%, carregador,
  Moto com bateria, cabo firme, não desconectar no flash.
- Emprestado = só ferramenta; sim do dono Termux/root; limpar no fim.
- Nunca --allow-unknown/--efs-clear/--bl-update/--verbose; nada de
  BL/CP/CSC/vbmeta junto. FAIL/vermelho: foto, não repetir cego.
- AVB-NONE: chance boa/moderada (espelha boot NONE aceito), mas
  vbmeta da unidade e trailer SignerVer02 no dtbo são desconhecidos;
  rejeição = download em segundos, volta pelo par de volta.
- Kernel pode morrer cedo sem console; pstore é evidência. Charging
  tetos intactos. Backup da unidade ANTES, sem backup não vai.

## 1) Backup A01 (Android v14, Termux, só leitura)

```sh
tsu
mkdir -p /sdcard/kernels/backup-round2
ls -l /dev/block/by-name/boot /dev/block/by-name/dtbo /dev/block/by-name/vbmeta
dd if=/dev/block/by-name/boot of=/sdcard/kernels/backup-round2/boot-v14-unidade.img bs=1048576
dd if=/dev/block/by-name/dtbo of=/sdcard/kernels/backup-round2/dtbo-stock-unidade.img bs=1048576
dd if=/dev/block/by-name/vbmeta of=/sdcard/kernels/backup-round2/vbmeta-unidade.img bs=1048576
sync
ls -lh /sdcard/kernels/backup-round2/
sha256sum /sdcard/kernels/backup-round2/*.img | tee /sdcard/kernels/backup-round2/SHA256SUMS.txt
```

Esperado boot 64 MiB, dtbo 8 MiB. by-name ausente = parar, mandar
ls /dev/block/by-name/, não adivinhar partição. Cópia fora do aparelho.

## 2) Preparar Moto G05 (Download, Termux su)

```sh
cp /sdcard/Download/AP_round2_1-dtbo-avbnone.tar /data/local/tmp/
cp /sdcard/Download/AP_round2_2-boot-510-degrau7.tar.gz /data/local/tmp/
cp /sdcard/Download/AP_volta_1-dtbo-stock.tar /data/local/tmp/
cp /sdcard/Download/AP_volta_2-boot-v14.tar.gz /data/local/tmp/
cd /data/local/tmp && gunzip -k AP_round2_2-boot-510-degrau7.tar.gz AP_volta_2-boot-v14.tar.gz
sha256sum /data/local/tmp/AP_round2_1-dtbo-avbnone.tar /data/local/tmp/AP_round2_2-boot-510-degrau7.tar /data/local/tmp/AP_volta_1-dtbo-stock.tar /data/local/tmp/AP_volta_2-boot-v14.tar /data/local/tmp/odin4
/data/local/tmp/odin4 -v
```

## 3) Round 2 (A01 download, OTG Moto, sem reboot entre flashes)

```sh
/data/local/tmp/odin4 -l
/data/local/tmp/odin4 -a /data/local/tmp/AP_round2_1-dtbo-avbnone.tar --check-only
/data/local/tmp/odin4 -a /data/local/tmp/AP_round2_2-boot-510-degrau7.tar --check-only
/data/local/tmp/odin4 -a /data/local/tmp/AP_round2_1-dtbo-avbnone.tar
/data/local/tmp/odin4 -a /data/local/tmp/AP_round2_2-boot-510-degrau7.tar
```

Conferir barra/PASS na tela do A01 entre os flashes, não só log.
Se o 1º falhar/vermelho: parar, foto, não flashar o boot.

## 4) Um boot cronometrado

Volume- + Power ~10 s, filmar do logo, não tocar botão, teto 3 min,
loop = force-off no 2º ciclo, calor/cheiro = force-off já.
Download em segundos = ABL/AVB rejeitou, kernel nem rodou.
13-16 s = ambíguo watchdog ABL/morte cedo. 15-30 s = panic pós-
takeover, kernel rodou. Logo >60 s = ABL passou. Texto fbcon =
kernel vivo, foto últimas linhas (garbled esperado). Android =
não abrir app, pstore+dmesg+uname na hora, charging via medidor
≤500 mA esperado pré-identidade.

## 5) Pstore antes de outro reboot

Android 5.10 ou após volta v14, primeira ação, Termux tsu:

```sh
tsu
mkdir -p /sdcard/pstore-round2
ls -la /sys/fs/pstore/ /data/misc/pstore/ 2>/dev/null
cp -a /sys/fs/pstore/. /sdcard/pstore-round2/ 2>/dev/null
cp -a /data/misc/pstore/. /sdcard/pstore-round2/ 2>/dev/null
ls -lh /sdcard/pstore-round2/ && sha256sum /sdcard/pstore-round2/*
```

Nunca rm/unlink em /sys/fs/pstore. console-ramoops com 5.10.276
prova kernel rodou; .enc.z cru pra VM; vazio também é dado.

## 6) Volta imediata se cair (download, mesmo cabo)

```sh
/data/local/tmp/odin4 -a /data/local/tmp/AP_volta_1-dtbo-stock.tar --check-only
/data/local/tmp/odin4 -a /data/local/tmp/AP_volta_2-boot-v14.tar --check-only
/data/local/tmp/odin4 -a /data/local/tmp/AP_volta_1-dtbo-stock.tar
/data/local/tmp/odin4 -a /data/local/tmp/AP_volta_2-boot-v14.tar
```

Volume- + Power, Android v14 touch/brilho/charging, pstore passo 5
antes de outro reboot. Devolver Moto limpo (apagar arquivos/root).
