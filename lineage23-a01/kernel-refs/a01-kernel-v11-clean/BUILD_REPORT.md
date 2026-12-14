# A01 kernel v11-clean — recriado do zero

Samsung Galaxy A01 SM-A015M (a01q), LineageOS 22 / Android 15.
Issue: https://github.com/01q9/projetos/issues/2
**Não testado em aparelho. Nada flashado, nenhum SSH no aparelho.**

## Por quê

v5–v10 caem no fastboot da Samsung antes do Android subir (logo,
aviso vermelho, aviso power, fastboot). Kernel stock reempacotado do
nosso jeito boota, então empacotamento é inocente e nosso kernel
morre cedo. Lizi autorizou recriar do zero com base ifoodplayer
(2026-12-13 02:29 -03). Uma variável: a base limpa boota?

## Base limpa

- Source: clone novo de ifoodplayer/android_kernel_samsung_a01q,
  commit ac651337be4d493f059339c3163546ccc20d5fa2 (lineage-19.1),
  mesmo commit de v2–v10, árvore sem nenhum patch antigo.
- Únicos patches: fixes de build herdados da v2 (includes de
  Makefile bluetooth/gpu/camera/ipa/usb, input_booster void,
  remoção de -Wno-undefined-optimized, IKCONFIG real em
  kernel/Makefile). Patch em build-fixes.patch. **Sem KernelSU,
  sem statx, sem overclock, sem audit/watchdog mexidos.**
- Toolchain: Android clang 14.0.6 (r450784d) + GCC ARM 10.3
  aarch64-none-linux-gnu (VM perdeu clang-14 do apt; upstream
  clang rejeita -Wno-undefined-optimized, por isso a remoção).

## Config — proveniência stock

Base = IKCONFIG extraído do kernel stock estável da ROM, NÃO
a01q_open_defconfig. Reconciliação PRONTO: o IKCONFIG stock não tem
PRONTO_WLAN (causa do WiFi morto v2–v4), então ligamos PRONTO_WLAN
e as opções Prima que o defconfig tinha e o stock não
(PRIMA_WLAN_LFR, LFR_MBB, QCOM_TDLS, WLAN_FEATURE_11W/SAE,
ENABLE_LINUX_REG — sem elas o prima nem compila).

Adições sobre o stock, só o necessário:
USER_NS, PID_NS, IPC_NS, SYSVIPC(+SYSCTL/COMPAT), CGROUP_DEVICE,
KPROBES/KRETPROBES, bloco Prima/PRONTO acima.
LOCALVERSION vazio (sem -KernelSU). Watchdog igual ao stock
(WATCHDOG/SOFT_WATCHDOG=y, que a v7 tinha desligado).

Diff vs v7: 59 linhas — v7 tinha LOCALVERSION=-KernelSU, módulos
=m virados =y (defconfig "build-in all drivers"), watchdog off,
KSU. v11-clean mantém =m do stock e watchdog do stock.

## Verificação

- Build EXIT=0. Image descomprimida 38.892.032 B, **exatamente o
  tamanho do kernel stock** (v7 era 41.005.568). Image.gz
  13.406.856 B.
- IKCONFIG extraído da Image: PRONTO_WLAN=y, USER_NS=y, PID_NS=y,
  SYSVIPC=y, CGROUP_DEVICE=y, KPROBES=y, sem KSU.
- Empacotamento v10 (id mkbootimg recalculado + AVB footer/vbmeta),
  ramdisk/DTBs originais byte-idênticos. repack-v11.py.
- Erros de build no caminho (btfm_slim include, prima TDLS/MFP,
  linux_reg_req, wrapper clang recursivo) — registrados em issue.

## Deliverables

- boot-a01q-v11-clean.img — 67.108.864 B,
  SHA-256 763de06a071ccd5ff3b09a30d5d3ce6a9e478136d311359360c61b60b1051fa4
- a01q-kernel-v11-clean-twrp.zip — 15 MB,
  SHA-256 cdef207b76f2675ca555eb1a800b53dc0b481e6f5cd06e34929453d593dc0021
- BUILD_REPORT.md, build-fixes.patch, config-v11-final, repack-v11.py

## Teste e riscos

Bateria >50%, backup stock no SD/pendrive já existe. Flashar pelo
TWRP (rcvr3) e ver se passa do logo. **Sem root** nesta versão
(sem KernelSU) — é só teste de boot/WiFi/USER_NS. Se bootar:
v12 = +KernelSU-Next 1.1.1/12851, v13 = +statx, uma variável por
vez. Se cair no fastbt01: a base ifoodplayer em si é incompatível
e o próximo passo é config ainda mais próxima do stock ou outra
source. Não patchar com Magisk. Rollback: restaurar boot stock
pelo TWRP (plano no papel).
