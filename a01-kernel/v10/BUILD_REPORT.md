# A01 kernel v10 — BUILD REPORT (correção de empacotamento, sem overclock)

Samsung Galaxy A01 SM-A015M (a01q), SDM439, LineageOS 22 / Android 15.
Issue: https://github.com/01q9/projetos/issues/2
**Não testado em aparelho físico. Correção NÃO provada. Nada flashado.**

## Detalhe decisivo (2026-12-13 01:37–01:39 -03)

O fastboot acontece ANTES do sistema subir: logo Samsung Galaxy A01,
aviso vermelho, aviso de apertar power, e cai na tela de fastboot
apertando ou esperando. v7/v8/v9 herdam; boot stock/ROM funciona;
remover PlayIntegrityFix não resolveu; wipe dalvik/cache não resolveu;
qualquer nível de bateria. Reconciliação com o relato anterior (v7
reiniciou no YouTube pro mesmo loop): crash/watchdog em runtime, e
depois o bootloader não consegue mais subir nossa imagem.

Isso aponta pra estágio bootloader/kernel inicial, não módulos/userdata.

## Comparação de imagens (original ROM vs v7 vs v9)

| campo | original | v7 | v9 |
|---|---|---|---|
| tamanho total | 67.108.864 | 67.108.864 | 67.108.864 |
| header | v2, page 2048, name msm8937 | idêntico | idêntico |
| kernel_addr/ramdisk_addr/tags | 0x80008000/0x82000000/0x81e00000 | idêntico | idêntico |
| cmdline, os_version 15.0.0 patch 2024-11 | — | idêntico | idêntico |
| kernel_size (gzip) | 13.046.537 | 13.443.814 | 13.883.994 |
| kernel descomprimido | 38.892.032 | 41.005.568 | 41.013.760 |
| ARM64 text_off/image_size/flags | 0x80000/0x2943000/0xa | 0x80000/0x2b49000/0xa | 0x80000/0x2b6b000/0xa |
| ramdisk | 1.709.399, hash 8f3eba44… | byte-idêntico | byte-idêntico |
| DTB (608.913, 2 blobs) | hash c344b543… | byte-idêntico | byte-idêntico |
| second/recovery_dtbo | 0 | 0 | 0 |
| SEANDROIDENFORCE | ausente | ausente | ausente |
| **id do header (mkbootimg SHA1)** | 98690a0a… (da imagem original) | **98690a0a… (copiado, errado)** | **98690a0a… (copiado, errado)** |
| **AVB footer + vbmeta embutido** | **presente: footer no fim, vbmeta 704 B em 15.372.288, hash descriptor 'boot', digest confere** | **ausente (zeros)** | **ausente (zeros)** |

Causa raiz do defeito: repack.py v1–v9 copiava a página de header
original mudando SÓ kernel_size, e preenchia com zeros até 64 MB.
Id velho + AVB removido em todas as nossas imagens.

Boot stock-com-KernelSU atual no aparelho: hash
f419914755177cd3827b0286edda080f80ec214d3f597f44f39ca40718f6d62f
(imagem não está na VM, não comparável byte a byte).

## Por que bootava antes e agora não (hipóteses ranqueadas)

1. **Empacotamento (id velho + sem AVB footer)**: defeito concreto e
   mensurável vs original. Bootloader desbloqueado tolerou por um
   tempo (v1–v7 bootaram, Flatpak/YouTube rodaram); estado persistente
   pós-crash (sec_debug/force-upload/boot counter/param) pode ter
   passado a recusar imagem sem estrutura AVB válida, caindo em
   fastboot antes do kernel. Stock com estrutura completa boota.
2. Crash precoce de kernel (antes de console) + watchdog/dload
   (CONFIG_QCOM_DLOAD_MODE=y) forçando fastboot; pstore vazio apoia
   watchdog em vez de panic. Config v7 vs IKCONFIG original difere
   pouco (USER_NS/PID_NS/IPC_NS/SYSVIPC/CGROUP_DEVICE/KPROBES/KSU,
   PRONTO_WLAN, =m→=y, watchdog off na v7 e restaurado na v9 — v9
   herdou mesmo assim, enfraquece essa linha).
3. Kernel maior (image_size 45,3 MB vs 43,2 MB) sobrepondo endereços
   de ramdisk/DTB — bootloader realoca, e bootou muitas vezes;
   improvável como causa determinística atual.
4. Clang 14 (nós) vs 16 (ROM) vs 10 (stock-KSU): sem evidência.
5. Módulos/userdata/bateria: descartados pelos testes dela.

## Mudança v10 (uma variável vs v9 sem OC)

Mesmo kernel/ramdisk/DTBs da v9 sem overclock, byte-idênticos.
Só empacotamento (repack-v10.py):
- id do header recalculado: e85804b3adce08b1363fea7ad160e836b6871fc1
  (diff vs v9 antes do vbmeta: exatamente 20 bytes, offsets 576–595)
- AVB vbmeta (704 B, estrutura idêntica à original, avbtool 1.3.0,
  algoritmo NONE) + footer: image_size 16.207.872, vbmeta em
  16.207.872, salt=sha256(kernel.gz), digest confere por verificação
  independente, igual ao original.

## Deliverables

- boot-a01q-userns-v10.img — 67.108.864 B,
  SHA-256 0a3259718d52c97894dbc6efa89f46ef889b0d679436c225a5ef12d90075aef4
- a01q-kernel-userns-v10-twrp.zip — SHA-256
  6bd88177cc6b32653da2891e86bc44fab202493560af8ded64db1b5a1a33a923
- repack-v10.py, BUILD_REPORT.md

## Teste sugerido / riscos

Bateria >50%, backup do boot stock no SD/pendrive já existe, plano de
resgate no papel. Flashar v10 (zip TWRP ou imagem), observar se passa
do logo. Se bootar: era empacotamento. Se cair no fastboot igual:
próximo isolamento é repack do kernel stock com nosso header/ramdisk
(packaging vs kernel, uma variável), e pegar log do bootloader.
Não patchar com Magisk. KernelSU-Next manager v1.1.1/12851.
