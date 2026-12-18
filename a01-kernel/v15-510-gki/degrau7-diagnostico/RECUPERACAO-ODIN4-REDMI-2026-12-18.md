# Recuperação A01 via odin4 no Redmi emprestado — PLANO A (2026-12-18)

TWRP não entra mais. Rota: Redmi Note 13 emprestado (KernelSU via
DirtyFrag, 98%) como host USB OTG, odin4 ARM64 como root, A01 em
download mode. Boot v14-oc, dtbo atual rejeitado, sem backup.

## Arquivos (links temporários pro Redmi, sem login no GitHub alheio)

- `AP_A015M_dtbo.tar` — 8.396.800 B, sha256
  `68aafa61cc1176f5c1556e6982470d9fa70c6308efc7560b05b8d0ee3293b19b`.
  Tar ustar puro (não .tar.md5), entrada única `dtbo.img`
  (8.388.608 B, sha256
  `d01e60aedd5219881dd7263d434ba8119588f7c7d233eb9c3cdd7b13c9fc6591`,
  dtbo stock assinado SM-A015F A015FXXU5BVG2 binary 5, trailer
  SignerVer02 + vbmeta RSA4096 + footer AVBf). Nome da entrada
  `dtbo.img` casa com o PIT (odin4 sanitiza .lz4/.img e compara
  com file_name/partition_name); slot AP é só organização.
- `odin4` — 1.848.744 B, sha256
  `53788a219d9506fd759c0b107ec9a4f77386bf50f6f64327154d0733e111d709`,
  static-pie aarch64, versão 7.3.1-ed47ba2. Nunca detectou Samsung
  real via OTG: detecção é estreia.

## ⚠️ Riscos ANTES dos comandos

- Aparelho emprestado: só rodar a ferramenta. Nada de módulo,
  desbloqueio, login no GitHub dela, abrir coisas do dono.
  Instalar Termux, conceder root ao Termux no KernelSU e
  `setenforce 0` temporário exigem sim explícito do dono, cada um.
- Não reiniciar o Redmi (root DirtyFrag pode ser temporário).
- Cabo de dados bom, adaptador OTG no Redmi (host), os dois com
  bateria, mesa firme, não tocar/desconectar durante o flash.
  Flash interrompido = dtbo parcial, recuperável repetindo (ABL
  vivo), mas não arriscar.
- Nunca `--allow-unknown` (pula entrada sem match e finge sucesso),
  `--efs-clear`, `--bl-update`, `--verbose/--debug` (query de
  modelo pode travar/bloquear), BL/CP/CSC junto, vbmeta junto.
- Desconhecidos: equivalência dtbo F↔M, vbmeta da unidade (pode
  pinar hash), KG STATE/binary da tela download (foto resolve),
  Termux no Redmi?, cabo/adaptador OTG de dados?, getenforce?
- Falha esperada segura: recusa pré-escrita (SW REV / SECURE CHECK
  FAIL (dtbo) / KG) não grava nada e não piora. PASS = gravou,
  não = bootou. Log do odin4 pode mascarar rejeição Auth/Size/
  Write como sucesso: conferir tela do A01 e boot real.

## Passos exatos

1. Baixar `odin4` e `AP_A015M_dtbo.tar` por link temporário no
   navegador do Redmi, pasta Download. Conferir nomes reais
   (navegador pode renomear).
2. Termux no Redmi, `su` (conceder root só ao Termux, revogar no
   fim). Registrar: `id; getenforce; uname -m` (esperado uid=0,
   Enforcing, aarch64). Sem Termux: só instalando com sim do dono.
3. Copiar e conferir:
   ```
   cp /sdcard/Download/odin4 /data/local/tmp/odin4
   cp /sdcard/Download/AP_A015M_dtbo.tar /data/local/tmp/AP_A015M_dtbo.tar
   chmod 755 /data/local/tmp/odin4
   sha256sum /data/local/tmp/odin4 /data/local/tmp/AP_A015M_dtbo.tar
   /data/local/tmp/odin4 -v
   ```
   Hashes têm que bater com os de cima; `-v` = 7.3.1-ed47ba2.
4. Foto da tela download do A01 (PRODUCT NAME, CURRENT BINARY,
   OEM/FRP LOCK, KG STATE, AP SWREV) antes de flashar.
5. Cabo: adaptador OTG USB-C→USB-A no Redmi + cabo USB-A→micro-USB
   de dados no A01. A01 já em Downloading: só plugar. Apagado:
   Volume+ e Volume− juntos + plugar cabo, depois Volume+ pra
   continuar. Não selecionar transferência de arquivos no Redmi.
6. Detecção:
   ```
   ls -l /dev/bus/usb/*/*
   /data/local/tmp/odin4 -l
   ```
   Esperado: nó novo `/dev/bus/usb/001/00X` listado (Samsung
   04e8:685d). Sem nó = cabo/adaptador/modo. Nó sem listagem ou
   LIBUSB_ERROR_ACCESS = provável SELinux; só então, com sim do
   dono e evidência, `setenforce 0` temporário e `setenforce 1`
   logo depois do flash, conferindo Enforcing. Nunca reboot.
7. Validar sem gravar (exige A01 conectado, lê PIT real):
   ```
   /data/local/tmp/odin4 -a /data/local/tmp/AP_A015M_dtbo.tar --check-only
   ```
   Esperado: `Validation completed successfully (check-only)`,
   A01 continua em Downloading. Falhou: parar, foto da saída.
8. Flashar SEM --reboot, pra conferir PASS antes:
   ```
   /data/local/tmp/odin4 -a /data/local/tmp/AP_A015M_dtbo.tar
   ```
   Esperado: barra no A01, `Flashing completed successfully` no
   Redmi, A01 fica em download com barra cheia. Conferir tela,
   depois reiniciar (Volume− + Power ~7–10 s). Esperado: logo →
   aviso unlock → LineageOS → Android, touch/brilho/charging ok.
   FAIL/linha vermelha: foto dos dois, não repetir às cegas.
9. Devolver o Redmi como estava: `rm /data/local/tmp/odin4
   /data/local/tmp/AP_A015M_dtbo.tar`, apagar downloads, revogar
   root do Termux, desinstalar Termux se instalado pra isso,
   `getenforce` igual ao inicial. Sem reboot de limpeza.
10. Se Android voltar: backup de verdade já (boot+dtbo+vbmeta,
    cópia fora do aparelho) antes de qualquer experimento 5.10.

## Se o doador for recusado

Linha vermelha distingue: SW REV (improvável, binary 5 = teto M),
SECURE CHECK (modelo F no signer), KG (custom bloqueado; doador
oficial tem mais chance que AVB-NONE). Próximas rotas, decisão
separada: dtbo de firmware oficial SM-A015M ZTO A015MUBS5CWI3
(binary 5, dtbo.img.lz4 no AP, via Bifrost/FUS ~3,4 GB); AVB-NONE
neutro (`dtbo-neutro-avbnone.img`, sha256
`0f3ebfb1194681b4c224f865679ebd002cb5190976d6b0ab92caea8ece5a6bfc`)
só como diagnóstico/par do 5.10 — com v14 não restaura Android
(sem overlay de placa). Nunca BL, nunca relock.

Nada flashado por nós, sem SSH.
