# A01 v10 isolation A — BUILD REPORT

Samsung Galaxy A01 SM-A015M (a01q). Issue: https://github.com/01q9/projetos/issues/2
**Imagem de teste, não testada em aparelho. Nada flashado, nenhum SSH.**

## Fato novo

V10 (kernel v9 sem OC, ID mkbootimg recalculado + AVB footer/vbmeta)
testada em 2026-12-13 01:59 -03: continua caindo na tela de fastboot
Samsung após logo/aviso vermelho/aviso power. Empacotamento ID/AVB
não era causa suficiente (correção mantida, era defeito real).

## Imagem A (isolamento de empacotamento)

Kernel, ramdisk e DTBs **stock da ROM**, byte-idênticos ao boot.img
original, reempacotados com a mesma lógica do repack-v10.py
(ID recalculado + AVB vbmeta/footer reconstruídos).

- boot-stock-repacked-isolation.img — 67.108.864 B,
  SHA-256 1d31e449f28209e22c9e361c8edcd7dfc0fb3a6e4e132b688977d8cbe6607f0d
- boot-stock-repacked-isolation-twrp.zip —
  SHA-256 51d5751c350c14dcb2e4c9a0c83a06913794357663c8814283c12a4599b682b3

Achado: o ID recalculado pelo algoritmo mkbootimg padrão
(1b284897…) **não bate** com o ID do boot stock original
(98690a0a…), nem incluindo recovery_dtbo vazio. A Samsung grava
outra coisa nesse campo; bootloader provavelmente ignora o ID.
Diferença A vs original: só ID (20 B) + salt/digest AVB derivados.

## Como interpretar o teste A

- A boota: nosso empacotamento está ok; o kernel v5–v10 crasha
  cedo (antes de console/pstore). Próximo passo é bisectar kernel
  (v5 vs v6 vs v7) ou config mínima a partir do IKCONFIG stock.
- A cai no fastboot: empacotamento ainda difere do stock em algo
  que o bootloader exige; comparar A vs original byte a byte
  (só ID/AVB diferem, então seria um dos dois).

B é a própria v10 (nosso kernel, empacotamento corrigido) — já
falhou, então B está respondido.

## Comparação de kernel (stock vs v9)

- Ambos gzip, sem DTB appendado no kernel (DTB separado no boot.img,
  byte-idêntico), header ARM64 text_offset 0x80000, flags 0xa.
- image_size: stock 0x2943000 (43,2 MB), v9 0x2b6b000 (45,3 MB).
  Ramdisk em 0x82000000, tags/DTB em 0x81e00000: kernel descomprimido
  v9 (41,0 MB) + image_size pode encostar na região do DTB se o
  bootloader não realocar — mas v5–v7 bootaram muitas vezes.
- Config v9 vs IKCONFIG stock: 65 diffs, nenhum de early boot
  clássico. Iguais: LTO_NONE, sem CFI/SCS, RELOCATABLE,
  RANDOMIZE_BASE, errata, PSCI, GIC, timer, watchdog (v9),
  EFI stub, MODULE_SIG_FORCE. Diffs: USER_NS/PID_NS/IPC_NS/SYSVIPC,
  KPROBES+KSU, CGROUP_DEVICE, PRONTO_WLAN, FUNCTION_TRACER/
  PSTORE_FTRACE, LOG_BUF_SHIFT 18, =m→=y alguns, e
  CONFIG_MACH_A01Q_* variantes ausentes na nossa config
  (source ifoodplayer lineage-19.1 genérica vs ROM Android 15).
- Clang 14 (nós) vs 16 (ROM) vs 10 (stock-KSU): sem evidência.
- DTBO da partição é o da ROM; nosso kernel lineage-19.1 pode
  divergir em drivers mdss/panel jd9365d/vidc/kgsl — mas falha é
  antes do sistema, com logo do bootloader, não do kernel.

## Causas ranqueadas agora

1. Crash precoce do nosso kernel (config/source mismatch) +
   watchdog/dload → fastboot, pstore vazio.
2. Tamanho/image_size do kernel vs endereços fixos.
3. Empacotamento residual (teste A decide).
4. DTBO/driver mismatch (mais runtime que early boot).

## Teste / riscos

Bateria >50%, backup stock no SD/pendrive, plano no papel.
Flashar A pelo TWRP, observar se passa do logo. Não patchar com
Magisk. KernelSU-Next manager v1.1.1/12851 (A é kernel stock sem
KSU nosso; root pode não subir, é só teste de boot).
