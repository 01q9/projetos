# odin4 ARM64 pro A01 — relatório de build

## O que é

Binário ARM64 do odin4 open source (https://github.com/Llucs/odin4), compilado
pra rodar no Samsung Galaxy A01 (SM-A015M) e flashear o Galaxy A10s em
Download Mode pelo cabo OTG, pra root via Magisk.

- Repo: https://github.com/Llucs/odin4
- Commit: `4735114fb024a8e18c0fb1c550ab69573b74f33f`
- Licença: Apache 2.0
- Versão reportada pelo binário: `7.3.1-ed47ba2`
- O código é uma implementação do protocolo Thor (Download Mode Samsung) via
  libusb: CLI em `src/cli/main.cpp`, protocolo em `src/usb/`, pacotes de
  firmware `.tar`/`.tar.md5` em `src/firmware/`, LZ4 embutido em `lib/lz4/`.

## Binário entregue

- Arquivo: `odin4` (nesta pasta)
- Tamanho: 1.848.744 bytes
- SHA-256: `53788a219d9506fd759c0b107ec9a4f77386bf50f6f64327154d0733e111d709`
- Formato: `ELF 64-bit LSB pie executable, ARM aarch64, static-pie linked, stripped`
- Target: `aarch64-linux-musl`, 100% estático (musl + libusb 1.0.27 +
  Crypto++ 8.9.0 + LZ4 linkados dentro). Não precisa de nenhuma biblioteca
  instalada: roda direto no shell root do Termux e também dentro do Alpine
  proot, sem depender de glibc nem do bionic do Android.
- Build: CMake Release, GUI Qt6 desligada, testes desligados, cross-compile
  com zig cc/c++ (clang) mirando `aarch64-linux-musl`, tudo com `-fPIC` pra
  sair static-pie.

## Verificação (só na VM, nada testado no aparelho)

- `file`: ELF64, ARM aarch64, static-pie, stripped. Sem interpretador
  dinâmico (não depende de loader nenhum).
- Rodado sob `qemu-aarch64-static` na VM:
  - `./odin4 -h` → imprime o usage completo, exit 0.
  - `./odin4 -v` → `odin4 version 7.3.1-ed47ba2`.
  - `./odin4 -l` → `No devices detected in Download Mode.`, exit 0
    (esperado: nenhum Samsung em Download Mode ligado na VM).
- NÃO foi testado no A01 nem flasheando aparelho nenhum. A detecção USB real
  via OTG só dá pra confirmar no teu A01 com o A10s ligado.

## Como usar no A01

Copia o binário `odin4` pra pasta Download do A01, abre o Termux e roda
como root:

```
tsu
cp /sdcard/Download/odin4 /data/local/tmp/odin4
chmod +x /data/local/tmp/odin4
/data/local/tmp/odin4 -h
```

### Detectar o A10s

Coloca o A10s em Download Mode, liga no A01 com cabo OTG bom e:

```
/data/local/tmp/odin4 -l
```

Tem que listar o caminho do aparelho, tipo `/dev/bus/usb/001/002`. Se der
`LIBUSB_ERROR_ACCESS`, confirma que tá rodando como root mesmo (`tsu`) e que
o OTG tá reconhecendo: `ls /dev/bus/usb/*/*`. Se listar mais de um aparelho,
seleciona com `-d /dev/bus/usb/001/002`.

## ⚠️ Avisos de risco — lê ANTES de flashear

- Desbloquear o bootloader do A10s **apaga todos os dados** dele e tripa o
  Knox pra sempre. Faz backup antes.
- Firmware de modelo/build errado = brick. Usa só o AP do firmware exato do
  teu A10s (mesmo modelo e build), corrigido pelo Magisk no próprio A10s.
- Cabo OTG ruim ou bateria fraca no meio do flash = brick. Cabo bom, os dois
  aparelhos carregados, e não mexe no cabo durante o flash.
- Não usa `--efs-clear` (mexe em IMEI/calibração) nem `--allow-unknown` sem
  saber exatamente o que tá fazendo.
- Primeiro roda o `--check-only` pra validar o arquivo sem gravar nada.

### Validar sem flashear

```
/data/local/tmp/odin4 -a /sdcard/Download/magisk_patched-XXXXX.tar --check-only
```

### Flashear o AP corrigido pelo Magisk

Só depois dos avisos acima, com o A10s em Download Mode e detectado no `-l`:

```
/data/local/tmp/odin4 -a /sdcard/Download/magisk_patched-XXXXX.tar --reboot
```

Troca `magisk_patched-XXXXX.tar` pelo nome real do arquivo que o Magisk
gerou. O `-a` é o slot AP, igual no Odin que você já conhece (`-b` BL,
`-c` CP, `-s` CSC, `-u` UMS). Pra root, só o AP corrigido basta; não
flasheia BL/CP/CSC junto sem necessidade.

Depois do reboot, abre o Magisk no A10s e deixa ele terminar a instalação
se pedir.
